#include "appfixture.h"
#include "image.h"
#include "settings.h"
#include "settingsdialog.h"
#include "thumbnailwidget/imagethumbnailwidget.h"

#include "logger/cloggerinterface.h"
#include "logger/scopedapplicationlog.h"

DISABLE_COMPILER_WARNINGS
#include <QApplication>
#include <QCloseEvent>
#include <QColor>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include <QHeaderView>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScreen>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QStatusTipEvent>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QWindow>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <functional>
#include <set>
#include <string>

// Every pixel differs from its neighbours, so that any resampling shows
static QImage noise(QSize size, quint32 seed)
{
	QImage image(size, QImage::Format_RGB32);
	QRandomGenerator generator(seed);
	for (int y = 0; y < size.height(); ++y)
		for (int x = 0; x < size.width(); ++x)
			image.setPixel(x, y, 0xff000000 | generator.generate());
	return image;
}

static QImage shownPixels(ImageThumbnailWidget& widget)
{
	return widget.grab().toImage().convertToFormat(QImage::Format_RGB32);
}

static bool appQuitsAfter(const std::function<void()>& userAction)
{
	static constexpr int StillRunning = 77;

	QTimer stillRunningTimer;
	QObject::connect(&stillRunningTimer, &QTimer::timeout, qApp, [] { QCoreApplication::exit(StillRunning); });
	QTimer::singleShot(0, qApp, [&] {
		userAction();
		stillRunningTimer.start(200);
	});
	return QApplication::exec() != StillRunning;
}

// True if the app quit
static bool triggerExit(QAction* exitAction)
{
	return appQuitsAfter([exitAction] { exitAction->trigger(); });
}

// Sent the way Qt delivers a click on the close button. QWidget::close() sends the window an event that is not spontaneous.
static void clickCloseButton(MainWindow& window)
{
	QCloseEvent event;
	QCoreApplication::sendEvent(window.windowHandle(), &event);
}

TEST_CASE_METHOD(AppFixture, "The main window stays open when it is shown for the first time", "[window]")
{
	window().show();
	QCoreApplication::processEvents();
	CHECK(window().isVisible());
}

TEST_CASE_METHOD(AppFixture, "Minimizing the main window hides it in the tray", "[window]")
{
	window().show();
	window().showMinimized();

	SECTION("The user minimized it")
	{
		CHECK(waitUntil([this] { return !window().isVisible(); }));
	}
	// Windows shows the window minimized at first if the app was started from a shortcut with "Run: Minimized"
	SECTION("It stays open when it is restored at once")
	{
		QMetaObject::invokeMethod(&window(), "restoreWindow");
		QCoreApplication::processEvents();
		CHECK(window().isVisible());
		CHECK_FALSE(window().isMinimized());
	}
}

TEST_CASE_METHOD(AppFixture, "Without a stored layout the main window is at least 960 wide if the screen is", "[window]")
{
	window().show();
	QCoreApplication::processEvents();
	const QSize screenSize = window().screen()->availableGeometry().size();
	CHECK(window().width() == std::min(std::max(960, screenSize.width() / 2), screenSize.width()));
	CHECK(window().height() <= screenSize.height());
}

TEST_CASE_METHOD(AppFixture, "The main window's layout is the same after a restart", "[window][restart]")
{
	const auto splitter = [this] { return window().findChild<QSplitter*>("splitter"); };
	const auto header = [this] { return window().findChild<QTreeWidget*>("_imageList")->header(); };

	addImages({ "a" });
	saveAsActiveList();
	restartApp();
	window().show();
	window().resize(700, 500);
	QCoreApplication::processEvents();

	const QList<int> defaultSizes = splitter()->sizes();
	splitter()->setSizes({ defaultSizes[0] + 40, defaultSizes[1] - 40 });
	const QList<int> sizes = splitter()->sizes();
	REQUIRE(sizes != defaultSizes);
	const int columnWidth = header()->sectionSize(ImageFormatColumn) + 30;
	header()->resizeSection(ImageFormatColumn, columnWidth);
	clickCloseButton(window());

	SECTION("The window is opened after the restart")
	{
		restartApp();
	}
	SECTION("The app was started once in between without opening the window")
	{
		restartApp();
		restartApp();
	}
	window().show();
	QCoreApplication::processEvents();
	CHECK(window().size() == QSize(700, 500));
	CHECK(splitter()->sizes() == sizes);
	CHECK(header()->sectionSize(ImageFormatColumn) == columnWidth);
}

TEST_CASE_METHOD(AppFixture, "The columns of an empty list have default widths for typical images", "[window][list]")
{
	auto* list = window().findChild<QTreeWidget*>("_imageList");
	CHECK(list->topLevelItemCount() == 0);
	for (const int column : { MarkerColumn, BppColumn, DimensionsColumn, FileSizeColumn, DisplayModeColumn, ImageFormatColumn })
	{
		CAPTURE(column);
		CHECK(list->columnWidth(column) < list->columnWidth(FileNameColumn));
	}
}

TEST_CASE_METHOD(AppFixture, "Changes to the list keep the user's column widths", "[window][list]")
{
	auto* list = window().findChild<QTreeWidget*>("_imageList");
	for (int column = 0; column < FolderColumn; ++column) // The last one stretches
		list->setColumnWidth(column, 60 + column);

	addImages({ "a", QString(100, 'b') });
	CHECK(changer().setWallpaper(1));
	list->selectAll();
	CHECK(QMetaObject::invokeMethod(&window(), "displayModeChosen", Q_ARG(int, 0)));
	for (int column = 0; column < FolderColumn; ++column)
	{
		CAPTURE(column);
		CHECK(list->columnWidth(column) == 60 + column);
	}
}

TEST_CASE_METHOD(AppFixture, "The tooltip of an image's name shows the full path", "[window][list]")
{
	addImages({ "a" });
	const auto* row = window().findChild<QTreeWidget*>("_imageList")->topLevelItem(0);
	CHECK(row->toolTip(FileNameColumn) == QDir::toNativeSeparators(imagePath("a")));
}

TEST_CASE_METHOD(AppFixture, "Dropped files are reported as copied although a move is proposed", "[window]")
{
	addImages({ "a" }); // Creates the file
	removeImages({ "a" });
	QMimeData mimeData;
	mimeData.setUrls({ QUrl::fromLocalFile(imagePath("a")) });
	const auto send = [this](QDropEvent& event) { static_cast<QObject&>(window()).event(&event); };

	SECTION("The source offers a copy")
	{
		const Qt::DropActions actions = Qt::CopyAction | Qt::MoveAction | Qt::LinkAction;
		QDragEnterEvent enter(QPointF(5, 5), actions, &mimeData, Qt::LeftButton, Qt::NoModifier);
		QDragMoveEvent move(QPointF(5, 5), actions, &mimeData, Qt::LeftButton, Qt::NoModifier);
		QDropEvent drop(QPointF(5, 5), actions, &mimeData, Qt::LeftButton, Qt::NoModifier);
		for (QDropEvent* event : { static_cast<QDropEvent*>(&enter), static_cast<QDropEvent*>(&move), &drop })
		{
			CAPTURE(event->type());
			event->setDropAction(Qt::MoveAction); // Not through the modifier keys: which one proposes a move depends on the platform
			send(*event);
			CHECK(event->isAccepted());
			CHECK(event->dropAction() == Qt::CopyAction);
		}
		CHECK(listedImages() == QStringList{ "a" });
	}
	SECTION("The source only offers a move")
	{
		QDragEnterEvent enter(QPointF(5, 5), Qt::MoveAction, &mimeData, Qt::LeftButton, Qt::NoModifier);
		QDropEvent drop(QPointF(5, 5), Qt::MoveAction, &mimeData, Qt::LeftButton, Qt::NoModifier);
		send(enter);
		CHECK_FALSE(enter.isAccepted());
		send(drop);
		CHECK_FALSE(drop.isAccepted());
		CHECK(listedImages().isEmpty());
	}
}

TEST_CASE_METHOD(AppFixture, "The status bar shows status tips", "[window]")
{
	QStatusTipEvent event("A tip");
	QCoreApplication::sendEvent(&window(), &event);
	CHECK(window().statusBar()->currentMessage() == "A tip");
}

TEST_CASE_METHOD(AppFixture, "Finding duplicate list entries selects only the repeated ones", "[window]")
{
	auto* rows = window().findChild<QTreeWidget*>("_imageList");
	const auto selectedIds = [rows] {
		std::set<qulonglong> ids;
		for (const QTreeWidgetItem* row : rows->selectedItems())
			ids.insert(row->data(0, IdRole).toULongLong());
		return ids;
	};

	addImages({ "a", "b", "c" });
	rows->selectAll();
	action("actionFind_duplicate_list_entries")->trigger();
	CHECK(selectedIds().empty());

	addImages({ "a", "b", "a" });
	rows->selectAll();
	action("actionFind_duplicate_list_entries")->trigger();
	CHECK(selectedIds() == std::set<qulonglong>{ changer().image(3).id(), changer().image(4).id(), changer().image(5).id() });
}

TEST_CASE_METHOD(AppFixture, "Images selected while the question about moving to Trash is open are not moved", "[window][deletion]")
{
	addImages({ "missing", "other" });
	REQUIRE(QFile::remove(imagePath("missing")));
	// Trash does not take an open file, so moving it by mistake would show another message box
	QFile otherFile(imagePath("other"));
	REQUIRE(otherFile.open(QIODevice::ReadOnly));

	auto* rows = window().findChild<QTreeWidget*>("_imageList");
	rows->clearSelection();
	const auto missingRows = rows->findItems("missing.png", Qt::MatchExactly, FileNameColumn);
	REQUIRE(missingRows.size() == 1);
	missingRows.front()->setSelected(true);

	// Chooses "Move to Trash" in the menu
	QTimer::singleShot(0, &window(), [] {
		auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
		CHECK(menu);
		if (!menu)
			return;
		menu->setActiveAction(menu->actions().front());
		QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
		QCoreApplication::sendEvent(menu, &enter);
	});
	dialogs.setCallbackDuringMessageBox([rows] { rows->selectAll(); });
	dialogs.answer({ QMessageBox::Ok, QMessageBox::Ok });
	QMetaObject::invokeMethod(&window(), "showImageListContextMenu", Q_ARG(QPoint, QPoint(5, 5)));

	CHECK(rows->selectedItems().size() == 2);
	CHECK(dialogs.takeNumMessageBoxes() == 2); // The question, and the message about the missing file
	CHECK(listedImages() == QStringList{ "missing", "other" });
}

TEST_CASE_METHOD(AppFixture, "Closing the main window hides it and keeps the app running", "[window][exit]")
{
	addImages({ "a" }); // An unsaved change: the app must not ask about it
	window().show();
	for (int i = 0; i < 2; ++i)
	{
		CAPTURE(i);
		REQUIRE(window().isVisible());
		CHECK_FALSE(appQuitsAfter([this] { clickCloseButton(window()); }));
		CHECK_FALSE(window().isVisible());
		CHECK(window().windowHandle()->handle() != nullptr); // See MainWindow::closeEvent()
		window().show();
	}
	CHECK(dialogs.takeNumMessageBoxes() == 0);
	CHECK(changer().isListModified());
}

// On macOS: Quit in the Dock, logging out
TEST_CASE_METHOD(AppFixture, "The app asks about unsaved changes when the system quits it", "[window][exit]")
{
	const bool windowVisible = GENERATE(false, true);
	CAPTURE(windowVisible);
	if (windowVisible)
		window().show();
	addImages({ "a" });

	SECTION("Cancel keeps the app running and its windows open")
	{
		dialogs.answer({ QMessageBox::Cancel });
		CHECK_FALSE(appQuitsAfter([] { QApplication::quit(); }));
		CHECK(window().isVisible() == windowVisible);
	}
	SECTION("Discard quits")
	{
		dialogs.answer({ QMessageBox::Discard });
		CHECK(appQuitsAfter([] { QApplication::quit(); }));
	}
	CHECK(dialogs.takeNumMessageBoxes() == 1);
}

TEST_CASE_METHOD(AppFixture, "Exit without unsaved changes quits without a question", "[window][exit]")
{
	CHECK(triggerExit(action("actionExit")));
	CHECK(dialogs.takeNumMessageBoxes() == 0);
}

TEST_CASE_METHOD(AppFixture, "Exit asks once about unsaved changes", "[window][exit]")
{
	const std::string windowState = GENERATE(as<std::string>{}, "never shown", "visible", "closed");
	CAPTURE(windowState);
	if (windowState != "never shown")
		window().show();
	if (windowState == "closed")
		clickCloseButton(window());
	addImages({ "a" });

	SECTION("Cancel keeps the app running")
	{
		dialogs.answer({ QMessageBox::Cancel });
		CHECK_FALSE(triggerExit(action("actionExit")));
		CHECK(changer().isListModified());
	}
	SECTION("Save keeps the app running when the dialog that asks for the file is cancelled")
	{
		dialogs.answer({ QMessageBox::Save });
		CHECK_FALSE(triggerExit(action("actionExit")));
		CHECK(changer().isListModified());
	}
	SECTION("Discard quits")
	{
		dialogs.answer({ QMessageBox::Discard });
		CHECK(triggerExit(action("actionExit")));
		CHECK(changer().isListModified());
	}
	SECTION("Save saves the list and quits")
	{
		dialogs.answer({ QMessageBox::Save });
		dialogs.chooseFile(path("list.wil"));
		CHECK(triggerExit(action("actionExit")));
		CHECK_FALSE(changer().isListModified());
		CHECK(changer().loadList(path("list.wil")));
		CHECK(listedImages() == QStringList{ "a" });
	}
	CHECK(dialogs.takeNumMessageBoxes() == 1);
}

TEST_CASE_METHOD(AppFixture, "Exit while the question about unsaved changes is open neither quits nor asks again", "[window][exit]")
{
	addImages({ "a" });
	REQUIRE(changer().saveList(path("other.wil")));
	addImages({ "b" });
	dialogs.setCallbackDuringMessageBox([this] { action("actionExit")->trigger(); });
	dialogs.answer({ QMessageBox::Cancel });

	SECTION("Exit opened the question")
	{
		CHECK_FALSE(triggerExit(action("actionExit")));
	}
	SECTION("Opening another list opened the question")
	{
		dropOnWindow(path("other.wil"));
	}
	CHECK(dialogs.takeNumMessageBoxes() == 1);
	CHECK(listedImages() == QStringList{ "a", "b" });
}

TEST_CASE_METHOD(AppFixture, "The About dialog shows the app's version", "[window]")
{
	const QString previousVersion = QApplication::applicationVersion();
	QApplication::setApplicationVersion("12.34.56");

	QStringList texts;
	QTimer::singleShot(0, &window(), [&texts] {
		QWidget* dialog = QApplication::activeModalWidget();
		CHECK(dialog);
		if (!dialog)
			return;
		for (const QLabel* label : dialog->findChildren<QLabel*>())
			texts.push_back(label->text());
		dialog->close();
	});
	action("action_About")->trigger();
	QApplication::setApplicationVersion(previousVersion);

	CHECK(texts.join('\n').contains("Version 12.34.56 "));
}

TEST_CASE_METHOD(AppFixture, "Report a bug shows the application log", "[window]")
{
	applicationLog().log("A logged line");

	QString shownLog;
	QTimer::singleShot(0, &window(), [&shownLog] {
		QWidget* dialog = QApplication::activeModalWidget();
		CHECK(dialog);
		if (!dialog)
			return;
		if (const auto* logView = dialog->findChild<QPlainTextEdit*>())
			shownLog = logView->toPlainText();
		dialog->close();
	});
	action("actionReport_a_Bug")->trigger();

	CHECK(shownLog.contains("A logged line"));
}

// These tests also hold with the environment variable QT_SCALE_FACTOR set to 1.25, 1.5, 1.75 or 2: the size is a multiple of 4 for this reason
TEST_CASE_METHOD(AppFixture, "The preview copies an image that has its size to the screen pixel by pixel", "[preview]")
{
	ImageThumbnailWidget widget;
	widget.resize(120, 88);
	const QSize sizeInPixels = widget.size() * widget.devicePixelRatioF();

	// The second image also replaces the first. Qt gives files named *@2x a pixel ratio of 2.
	quint32 seed = 0;
	for (const char* fileName : { "a.png", "b@2x.png" })
	{
		CAPTURE(fileName);
		const QImage image = noise(sizeInPixels, ++seed);
		REQUIRE(image.save(path(fileName)));
		REQUIRE(widget.displayImage(Image(path(fileName))));
		CHECK(shownPixels(widget) == image);
	}
}

TEST_CASE_METHOD(AppFixture, "The preview fits the image in and centers it also after a resize", "[preview]")
{
	QImage image(1200, 400, QImage::Format_RGB32);
	image.fill(Qt::darkCyan);
	REQUIRE(image.save(path("a.png")));

	ImageThumbnailWidget widget;
	REQUIRE(widget.displayImage(Image(path("a.png"))));
	for (const QSize size : { QSize(120, 88), QSize(240, 120) })
	{
		CAPTURE(size);
		widget.resize(size);
		const QImage shown = shownPixels(widget);
		const int imageHeight = shown.width() / 3;
		const int top = (shown.height() - imageHeight) / 2;

		for (const int x : { 0, shown.width() - 1 })
		{
			CHECK(shown.pixelColor(x, top - 2) != QColor(Qt::darkCyan));
			CHECK(shown.pixelColor(x, top + 1) == QColor(Qt::darkCyan));
			CHECK(shown.pixelColor(x, top + imageHeight - 2) == QColor(Qt::darkCyan));
			CHECK(shown.pixelColor(x, top + imageHeight + 1) != QColor(Qt::darkCyan));
		}
	}
}

TEST_CASE_METHOD(AppFixture, "The Settings dialog saves on OK only", "[settings]")
{
	const auto enterIntervalAndPress = [](int interval, QDialogButtonBox::StandardButton button) {
		SettingsDialog dialog;
		QTimer::singleShot(0, &dialog, [&] {
			dialog.findChild<QSpinBox*>("_spSwitchInterval")->setValue(interval);
			dialog.findChild<QDialogButtonBox*>()->button(button)->click();
		});
		static constexpr int StaysOpen = -1;
		QTimer::singleShot(5000, &dialog, [&dialog] { dialog.done(StaysOpen); });
		return dialog.exec();
	};

	CHECK(enterIntervalAndPress(777, QDialogButtonBox::Ok) == QDialog::Accepted);
	CHECK(WallpaperChanger::interval() == 777);
	CHECK(enterIntervalAndPress(888, QDialogButtonBox::Cancel) == QDialog::Rejected);
	CHECK(WallpaperChanger::interval() == 777);
}
