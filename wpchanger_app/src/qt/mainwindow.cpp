#include "mainwindow.h"
#include "appdialogs/caboutdialog.h"
#include "appdialogs/reportbugdialog.h"

#include "imagedeletion.h"
#include "imagelist/imagelistdelegate.h"
#include "imagelist/qtimagelistitem.h"
#include "settingsdialog.h"
#include "settings.h"
#include "settings/csettings.h"
#include "theme.h"
#include "assert/advanced_assert.h"
#include "logger/scopedapplicationlog.h"
#include "qtcore_helpers/displayformatting.hpp"
#include "timing/ctimeelapsed.h"
#include "utils/filemanager.h"
#include "widgets/cpersistenceenabler.h"
#include "widgets/widgetutils.h"

DISABLE_COMPILER_WARNINGS
#include "ui_mainwindow.h"

#include <QCloseEvent>
#include <QDir>
#include <QFileDialog>
#include <QTreeView>
#include <QUrl>
#include <QFile>
#include <QDropEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QMessageBox>
#include <QtAlgorithms>
#include <QDebug>
#include <QIcon>
#include <QImage>
#include <QMimeData>
#include <QPixmap>
#include <QStringBuilder>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QMenu>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollBar>
#include <QSessionManager>
#include <QShowEvent>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <map>
#include <optional>
#include <utility>
#include <vector>

static void fitColumnsToSampleRow(QTreeWidget* list)
{
	// The longest values to expect, but only a typical name and folder: these two can be of any length
	QTreeWidgetItem sampleRow{ QStringList{ "▶", "mountain-lake-sunrise-3840x2160.jpg", "0.09", "15360x8640", "99999 KB", displayModeName(STRETCHED), "JPEG",
		"C:/Users/Username/Pictures/Wallpapers" } };
	assert_r(sampleRow.columnCount() == list->columnCount());

	list->addTopLevelItem(&sampleRow);
	for (int column = 0; column < list->columnCount(); ++column)
		list->resizeColumnToContents(column);
	// The destructor of sampleRow removes it from the list
}

static QString damagedEntriesMessage(size_t numEntries)
{
	return QString("Damaged entries skipped in the image list: %1").arg(numEntries);
}

static QIcon appIconForTray()
{
	const QIcon appIcon(":/app-icon.ico");
#ifdef Q_OS_WIN
	// Qt multiplies the tray icon's size in screen pixels by the device pixel ratio once more, and would pass a frame that is too large (6.12.1).
	// It passes the right one if there is no other: QIcon never enlarges a frame.
	const int size = qRound(16 * QGuiApplication::primaryScreen()->devicePixelRatio());
	return appIcon.pixmap(QSize(size, size), 1.0);
#else
	return appIcon;
#endif
}

static QIcon grayscaleIcon(const QIcon& icon)
{
	QIcon result;
	for (const QSize& size : icon.availableSizes())
	{
		QImage image = icon.pixmap(size, 1.0).toImage().convertToFormat(QImage::Format_ARGB32);
		for (int y = 0; y < image.height(); ++y)
		{
			QRgb* line = reinterpret_cast<QRgb*>(image.scanLine(y));
			for (int x = 0; x < image.width(); ++x)
			{
				const int gray = qGray(line[x]);
				line[x] = qRgba(gray, gray, gray, qAlpha(line[x]));
			}
		}
		result.addPixmap(QPixmap::fromImage(image));
	}
	return result;
}

MainWindow::MainWindow(WallpaperChanger& wpChanger, QWidget *parent) :
	QMainWindow(parent),
	ui(new Ui::MainWindow),
	_switchingTrayIcon(appIconForTray()),
	_stoppedTrayIcon(grayscaleIcon(_switchingTrayIcon)),
	_trayIcon(_stoppedTrayIcon, this),
	_browserWindow(wpChanger),
	_duplicatesWindow(wpChanger),
	_wpChanger(wpChanger),
	_duplicateFileSearch(wpChanger)
{
	ui->setupUi(this);

	// The default size is half the screen, but wide enough to show a part of the "Folder" column
	const QRect screenArea = screen()->availableGeometry();
	const QSize defaultSize = (screenArea.size() / 2).expandedTo(QSize(960, 550)).boundedTo(screenArea.size());
	resize(defaultSize);
	move(QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, defaultSize, screenArea).topLeft()); // Places the frame: the title bar stays on the screen
	enablePersistence(this, "MainWindow", CPersistenceEnabler::Delayed{ true }, CPersistenceEnabler::SetDefaultSize{ false });

	_trayIcon.setParent(this);
	_trayIcon.show();
	connect(&_trayIcon, &QSystemTrayIcon::activated, this, &MainWindow::trayIconActivated);


	ui->_imageList->setItemDelegate(new ImageListDelegate(this));
	ui->_imageList->viewport()->setAttribute(Qt::WA_Hover); // Not every platform enables it
	ui->_imageList->sortByColumn(FileNameColumn, Qt::AscendingOrder);
	fitColumnsToSampleRow(ui->_imageList); // The stored widths replace these when the window is first shown

	ui->statusBar->addWidget(&_statusBarMsgLabel);

	_statusBarTimeToSwitchLabel.setObjectName("timeToSwitchLabel"); // For the stylesheet
	_statusBarTimeToSwitchLabel.setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	_statusBarTimeToSwitchLabel.setToolTip("Time until next switch");
	ui->statusBar->addWidget(&_statusBarTimeToSwitchLabel);


	ui->statusBar->addWidget(&_statusBarNumImages);

	connect(ui->actionAdd_Images, &QAction::triggered, this, &MainWindow::onAddImagesTriggered);
	connect(ui->_imageList, &QTreeWidget::currentItemChanged, this, &MainWindow::onImgSelected);
	connect(ui->_imageList, &QTreeWidget::doubleClicked, this, &MainWindow::onWPDblClick);
	connect(ui->actionSave_Image_List, &QAction::triggered, this, &MainWindow::saveImageList);
	connect(ui->actionSave_Image_List_As, &QAction::triggered, this, &MainWindow::saveImageListAs);
	connect(ui->actionLoad_Image_List, &QAction::triggered, this, &MainWindow::loadImageList);
	for (const WPOPTIONS mode : AllDisplayModes)
		if (displayModeOnThisSystem(mode) == mode)
			ui->_wpModeComboBox->addItem(displayModeName(mode), int(mode));
	connect(ui->_wpModeComboBox, &QComboBox::activated, this, &MainWindow::displayModeChosen);
	connect(ui->actionBrowser, &QAction::triggered, this, &MainWindow::openImageBrowser);
	connect(ui->actionSettings, &QAction::triggered, this, &MainWindow::openSettings);
	connect(ui->actionSearch_images_by_file_name, &QAction::triggered, this, &MainWindow::search);
	connect(ui->actionFind_duplicate_files_on_disk, &QAction::triggered, this, &MainWindow::findDuplicateFiles);
	connect(ui->actionFind_duplicate_list_entries, &QAction::triggered, this, &MainWindow::findDuplicateEntries);
	connect(ui->actionRemove_Non_Existent_Entries, &QAction::triggered, this, &MainWindow::removeNonExistingEntries);
	connect(ui->actionExit, &QAction::triggered, this, &MainWindow::exitApp);
	qApp->installEventFilter(this); // For QEvent::Quit
	// The system is shutting down or logging off.
	// On Windows this is the last chance to stop it: QEvent::Quit comes too late.
	// On macOS questions are not allowed here: eventFilter() asks on QEvent::Quit, which can still stop it.
	connect(qApp, &QGuiApplication::commitDataRequest, this, [this](QSessionManager& sessionManager) {
		if (!_wpChanger.isListModified() || !sessionManager.allowsInteraction())
			return;
		_discardConfirmed = offerToSaveList();
		if (!_discardConfirmed)
			sessionManager.cancel();
	});
	connect(ui->actionReport_a_Bug, &QAction::triggered, this, &MainWindow::reportBug);
	connect(ui->action_About, &QAction::triggered, this, &MainWindow::onActionAboutTriggered);

	for (QAction* action : { ui->actionDelete_Current_Wallpaper_From_Disk, ui->actionDelete_Current_Wallpaper_And_Switch_To_Next })
		action->setText(action->text().arg(trashName()));

	ui->actionPrevious_Wallpaper->setIcon(themeIcon("previous"));
	ui->actionNext_wallpaper->setIcon(themeIcon("next"));
	ui->actionStop_Switching->setIcon(themeIcon("stop"));
	ui->actionStart_switching->setIcon(themeIcon("start"));
	ui->actionRemove_Current_Image_from_List->setIcon(themeIcon("remove-from-list"));
	ui->actionDelete_Current_Wallpaper_From_Disk->setIcon(themeIcon("trash"));
	ui->actionDelete_Current_Wallpaper_And_Switch_To_Next->setIcon(themeIcon("trash-and-next"));

	connect(ui->actionPrevious_Wallpaper, &QAction::triggered, this, &MainWindow::previousWallpaper);
	connect(ui->actionNext_wallpaper, &QAction::triggered, this, &MainWindow::nextWallpaper);
	connect(ui->actionStop_Switching, &QAction::triggered, this, &MainWindow::stopSwitching);
	connect(ui->actionStart_switching, &QAction::triggered, this, &MainWindow::resumeSwitching);

	connect(ui->actionRemove_Current_Image_from_List, &QAction::triggered, this, &MainWindow::removeCurrentWp);
	connect(ui->actionDelete_Current_Wallpaper_From_Disk, &QAction::triggered, this, &MainWindow::deleteCurrentWp);
	connect(ui->actionDelete_Current_Wallpaper_And_Switch_To_Next, &QAction::triggered, this, &MainWindow::deleteCurrentAndSwitchToNext);

	_imageListFilterDialog.setParent(ui->_imageList);
	_imageListFilterDialog.hide();
	connect(&_imageListFilterDialog, &CFilterDialog::filterTextChanged, this, &MainWindow::searchByFilename);

	setAcceptDrops(true);

	_wpChanger.addSubscriber(this);
	timeToNextSwitch(_wpChanger.interval());

	connect(ui->_imageList, &QTreeWidget::customContextMenuRequested, this, &MainWindow::showImageListContextMenu);

	const QString listFileName(CSettings().value(SETTINGS_IMAGE_LIST_FILE).toString());
	if (!listFileName.isEmpty())
	{
		if (const std::optional<size_t> numDamagedEntries = _wpChanger.loadList(listFileName))
		{
			if (*numDamagedEntries > 0)
				setStatusBarMessage(damagedEntriesMessage(*numDamagedEntries));

			_currentListFileName = listFileName;

			if (const std::optional<ImageId> currentWallpaper = _wpChanger.currentWallpaper())
				_wpChanger.setWallpaper(*currentWallpaper);

			if (CSettings().value(SETTINGS_START_SWITCHING_ON_STARTUP, SETTINGS_DEFAULT_AUTOSTART).toBool())
				_wpChanger.startSwitchingWithSavedCountdown();
		}
		else
			setStatusBarMessage("Failed to load the image list " + QDir::toNativeSeparators(listFileName));
	}
	else
		_statusBarMsgLabel.setText("Start by dragging and dropping images");
	updateWindowTitle();

	_progressBar.setVisible(false);
	ui->statusBar->addWidget(&_progressBar);
	_cancelSearchButton.setObjectName("cancelSearchButton"); // For the stylesheet
	_cancelSearchButton.setText("✕");
	_cancelSearchButton.setToolTip("Cancel the search");
	_cancelSearchButton.setVisible(false);
	ui->statusBar->addWidget(&_cancelSearchButton);
	connect(&_cancelSearchButton, &QToolButton::clicked, this, [this] {
		_duplicateFileSearch.cancel();
		setStatusBarMessage("Search cancelled");
	});
	connect(&_duplicateFileSearch, &DuplicateFileSearch::progress, this, &MainWindow::showDuplicateSearchProgress);
	connect(&_duplicateFileSearch, &DuplicateFileSearch::finished, this, [this](const std::vector<DuplicateSet>& sets) {
		setDuplicateSearchRunning(false);
		setStatusBarMessage(sets.empty() ? "No duplicate images found" : "");
		if (!sets.empty())
			_duplicatesWindow.showDuplicateFiles(sets);
	});
	connect(&_duplicateFileSearch, &DuplicateFileSearch::cancelled, this, [this] { setDuplicateSearchRunning(false); });
}

MainWindow::~MainWindow()
{
	_wpChanger.removeSubscriber(this);
	delete ui;
}

//Displays a given message in the status bar
void MainWindow::setStatusBarMessage( const QString& msg )
{
	_statusBarMsgLabel.setText(msg);
}

//Updates the contents of image list control according to _wpChanger::_imageList
void MainWindow::updateImageList(bool totalUpdate)
{
	disconnect(ui->_imageList, &QTreeWidget::currentItemChanged, this, &MainWindow::onImgSelected);
	CTimeElapsed stopWatch(true);

	_discardConfirmed = false;
	updateWindowTitle();

	if (totalUpdate)
	{
		// Cleaning up the whole list of QTreeWidget items
		for (auto it = _imageListWidgetItems.begin(); it != _imageListWidgetItems.end(); ++it)
		{
			delete it->second; // This both deletes the item and removes it from the widget: http://qt-project.org/doc/qt-4.8/qtreewidgetitem.html#dtor.QTreeWidgetItem
		}
		_imageListWidgetItems.clear();
	}

	decltype(_imageListWidgetItems) newImageListWidgetItems;
	const std::optional<ImageId> currentWallpaper = _wpChanger.currentWallpaper();
	for (const auto& [id, image] : _wpChanger.images())
	{
		QtImageListItem* item = nullptr;
		if (const auto existingItem = _imageListWidgetItems.find(id); existingItem != _imageListWidgetItems.end())
		{
			item = existingItem->second;
			_imageListWidgetItems.erase(existingItem);
		}
		else
		{
			item = new QtImageListItem(id, image);
			if (!_wpChanger.imageExists(id))
				item->setFileMissing();
			ui->_imageList->addTopLevelItem(item);
		}

		item->setCurrent(id == currentWallpaper);
		newImageListWidgetItems[id] = item;
	}

	// Cleaning up entries for no longer existing images
	for (auto it = _imageListWidgetItems.begin(); it != _imageListWidgetItems.end(); ++it)
	{
		delete it->second; // This both deletes the item and removes it from the widget: http://qt-project.org/doc/qt-4.8/qtreewidgetitem.html#dtor.QTreeWidgetItem
	}

	// Updating the list
	_imageListWidgetItems = newImageListWidgetItems;

	const int topLevelItemCount = ui->_imageList->topLevelItemCount();
	assert_r(_imageListWidgetItems.size() == (size_t)topLevelItemCount);

	connect(ui->_imageList, &QTreeWidget::currentItemChanged, this, &MainWindow::onImgSelected);
	_statusBarNumImages.setText(QString ("%1 images in the list").arg(_wpChanger.numImages()));
	qDebug() << "Updating list of " << _wpChanger.numImages() << " items took " << stopWatch.elapsed() / 1000.0f <<"sec";
}

void MainWindow::addImagesFromDirecoryRecursively(const QString& path)
{
	const QFileInfo info(path);
	if (info.exists())
	{
		if (info.isDir())
		{
			const QDir dir(path);
			const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
			for (int i = 0; i < entries.size(); ++i)
			{
				addImagesFromDirecoryRecursively(entries[i].absoluteFilePath());
			}
		}
		else if (info.isFile() && WallpaperChanger::isSupportedImageFile(path))
		{
			//Attempt to add and indicate the result
			if (!_wpChanger.addImage(path))
				setStatusBarMessage(path + " : " + "failed to open as image");
		}
	}
}

bool MainWindow::offerToSaveList()
{
	if (!_wpChanger.isListModified())
		return true;

	// The tray menu and the system's shutdown can get here again while the question is open
	if (_offeringToSaveList)
		return false;
	const QScopedValueRollback offering(_offeringToSaveList, true);

	switch (QMessageBox::question(this, "Save changes?", "The image list was modified, do you want to save changes?",
		QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save))
	{
	case QMessageBox::Save:
		return saveImageList();
	case QMessageBox::Discard:
		return true;
	default:
		return false;
	}
}

bool MainWindow::event(QEvent * event)
{
	if(event->type() == QEvent::WindowStateChange && isMinimized())
	{
		QTimer::singleShot(0, this, [this] {
			if (isMinimized()) // restoreWindow() may have restored it since
				hide();
		});
	}

	return QMainWindow::event(event);
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
	// Every way to quit sends this event, before any window closes. Ignoring it keeps the app running.
	if (event->type() == QEvent::Quit && watched == qApp && !_discardConfirmed && !offerToSaveList())
	{
		event->ignore();
		return true;
	}

	return QMainWindow::eventFilter(watched, event);
}

void MainWindow::showEvent(QShowEvent* event)
{
	QMainWindow::showEvent(event);

	if (!std::exchange(_scrollToWallpaperWhenShown, false))
		return;

	// Later: the stored window size, splitter position and sort order are restored during the first show, and the list is laid out after it
	QTimer::singleShot(0, this, [this] {
		if (const std::optional<ImageId> currentWallpaper = _wpChanger.currentWallpaper())
			scrollListToImage(*currentWallpaper);
	});
}

void MainWindow::closeEvent(QCloseEvent* event)
{
	// Spontaneous: the user closes the window. Otherwise the app is quitting, and ignoring the event would stop that.
	if (event->spontaneous())
	{
		// Accepting the event would destroy the native window. On Windows, Qt only emits commitDataRequest while the app has one, even if hidden.
		event->ignore();
		hide();
	}
}

void MainWindow::exitApp()
{
	_discardConfirmed = false; // An answer given for a shutdown that was cancelled since does not count
	QApplication::quit();
}

// Launch the search UI
void MainWindow::search()
{
	_imageListFilterDialog.display();
}

// Search the list by given filename pattern
void MainWindow::searchByFilename(QString name)
{
	if (!name.isEmpty())
	{
		if (!name.startsWith("*"))
			name.prepend("*");
		if (!name.endsWith("*"))
			name.append("*");

		const auto matchingItems = ui->_imageList->findItems(name, Qt::MatchWildcard, FileNameColumn);

		for (int i = 0; i < ui->_imageList->topLevelItemCount(); ++i)
			ui->_imageList->topLevelItem(i)->setHidden(true);

		for (auto& item : matchingItems)
			item->setHidden(false);
	}
	else
	{
		for (int i = 0; i < ui->_imageList->topLevelItemCount(); ++i)
			ui->_imageList->topLevelItem(i)->setHidden(false);
	}
}

// Show the files that are in the list more than once in their own window
void MainWindow::findDuplicateEntries()
{
	// The entries of each file. By file name, because isSameFile() is slow: only files of the same name are compared.
	std::map<QString, std::vector<DuplicateSet>> filesByName;
	for (const auto& [id, image] : _wpChanger.images())
	{
		const DuplicateFile entry{ .path = image.imageFilePath(), .size = image.params()._fileSize, .modified = {}, .imageIds = { id } };
		std::vector<DuplicateSet>& files = filesByName[image.imageFileName().toCaseFolded()];
		const auto sameFile = std::ranges::find_if(files, [&entry](const DuplicateSet& entries) { return isSameFile(entries.front().path, entry.path); });
		if (sameFile != files.end())
			sameFile->push_back(entry);
		else
			files.push_back(DuplicateSet{ entry });
	}

	std::vector<DuplicateSet> repeatedEntries;
	for (auto& [name, files] : filesByName)
		for (DuplicateSet& entries : files)
			if (entries.size() > 1)
				repeatedEntries.push_back(std::move(entries));

	setStatusBarMessage(repeatedEntries.empty() ? "No duplicate list entries found" : "");
	if (!repeatedEntries.empty())
		_duplicatesWindow.showRepeatedEntries(repeatedEntries);
}

// Find duplicate files on disk and show them in their own window
void MainWindow::findDuplicateFiles()
{
	setStatusBarMessage("Searching for duplicate images...");
	setDuplicateSearchRunning(true);
	_duplicateFileSearch.start();
}

void MainWindow::removeNonExistingEntries()
{
	_wpChanger.removeNonexistentEntries();
}

// Removes current wallpaper from list
void MainWindow::removeCurrentWp()
{
	if (const std::optional<ImageId> currentWallpaper = _wpChanger.currentWallpaper())
		_wpChanger.removeImages({ *currentWallpaper });
}

// Moves the file of the current wallpaper to Trash
void MainWindow::deleteCurrentWp()
{
	if (const std::optional<ImageId> currentWallpaper = _wpChanger.currentWallpaper())
		moveImagesToTrashInteractive(_wpChanger, { *currentWallpaper }, this);
}

void MainWindow::deleteCurrentAndSwitchToNext()
{
	deleteCurrentWp();
	nextWallpaper();
}

void MainWindow::reportBug()
{
	ReportBugDialog::show(this, applicationLog(), QUrl("https://github.com/VioletGiraffe/desktop-wallpaper-switcher/issues"));
}

//Request to show "About" window
void MainWindow::onActionAboutTriggered()
{
	// Qt is intentionally not listed: CAboutDialog adds it. The licenses are in NOTICE.
	const CAboutDialog::Acknowledgement acknowledgements[] = {
		{ "Hash map", "unordered_dense by martinus", "https://github.com/martinus/unordered_dense", "MIT" },
		{ "Move-only function wrapper", "function2 by Naios", "https://github.com/Naios/function2", "BSL 1.0" },
		{ "Unit testing framework", "Catch2 v2 by catchorg", "https://github.com/catchorg/Catch2/tree/v2.x", "BSL 1.0" },
	};

	CAboutDialog dialog(QApplication::applicationVersion(), this, "2013");
	dialog.addAcknowledgements(acknowledgements);
	dialog.exec();
}

//Triggers a dialog window to add images to a list
void MainWindow::onAddImagesTriggered()
{
	const QString location = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);

	QStringList images = QFileDialog::getOpenFileNames(
		this,
		"Select one or more images to add",
		location,
		"Images (*." + WallpaperChanger::supportedImageFileExtensions().join(" *.") + ")");

	if (! (images.empty() ))
	{
		CTimeElapsed stopWatch(true);
		QStringList::const_iterator it = images.begin();
		for (; it != images.end(); ++it)
		{
			if (WallpaperChanger::isSupportedImageFile(*it))
				if (!_wpChanger.addImage(*it))
					setStatusBarMessage(*it + " : " + "failed to open as image");
		}
		ui->ImageThumbWidget->displayImage(images.back());
		ui->ImageThumbWidget->update();

		qDebug() << "Opening " << images.size() << "items took " << stopWatch.elapsed() / 1000.0f <<"secs";
	}
}

void MainWindow::onImgSelected(QTreeWidgetItem* current, QTreeWidgetItem* /*prev*/)
{
	if (!current)
		return;

	const Image& image = _wpChanger.image(imageIdOf(current));
	ui->ImageThumbWidget->displayImage(image);
	displayImageInfo(image);
}

void MainWindow::dropEvent(QDropEvent * de)
{
	WidgetUtils::acceptDropAsCopy(de);
	if (!de->isAccepted())
		return;

	CTimeElapsed stopWatch(true);
	const QList<QUrl> urls = de->mimeData()->urls();

	if (urls.size() == 1 && urls.front().toLocalFile().endsWith(".wil", Qt::CaseInsensitive))
	{
		// Queued: a message box shown from here would block the application the file is dragged from
		QMetaObject::invokeMethod(this, [this, filename = urls.front().toLocalFile()] { openImageList(filename); }, Qt::QueuedConnection);
		return;
	}

	_wpChanger.enableListUpdateCallbacks(false);

	//For every dropped file
	for (const QUrl& url : urls)
		addImagesFromDirecoryRecursively(url.toLocalFile());

	_wpChanger.enableListUpdateCallbacks(true);
	updateImageList(false);

	qDebug() << "Dropping " << urls.size() << "Items took " << stopWatch.elapsed() / 1000.0f <<"secs";
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
	if (event->mimeData()->hasUrls())
		WidgetUtils::acceptDropAsCopy(event);
}

void MainWindow::dragMoveEvent(QDragMoveEvent *event)
{
	// Qt only sends it after dragEnterEvent() has accepted the drag. Shift may be pressed since.
	WidgetUtils::acceptDropAsCopy(event);
}

void MainWindow::onWPDblClick( QModelIndex )
{
	const QTreeWidgetItem* item = ui->_imageList->currentItem();
	// The mouse button is still pressed: if the rows moved now, the slightest mouse movement would select all rows between the clicked one and the cursor
	const QScopedValueRollback noScrolling(_scrollToNewWallpaper, false);
	if (!_wpChanger.setWallpaper(imageIdOf(item)))
	{
		setStatusBarMessage("Failed to set selected picture as a wallpaper");
	}
}

// Display mode chosen for the selected images
void MainWindow::displayModeChosen(int comboBoxIndex)
{
	const WPOPTIONS mode = WPOPTIONS(ui->_wpModeComboBox->itemData(comboBoxIndex).toInt());
	for (const ImageId id : selectedImageIds())
	{
		_wpChanger.setStretchMode(id, mode);
		_imageListWidgetItems.at(id)->setDisplayMode(mode);
	}

	_discardConfirmed = false;
	updateWindowTitle();
}

// Image browser requested
void MainWindow::openImageBrowser()
{
	_browserWindow.showMaximized();
}

void MainWindow::showImageListContextMenu(const QPoint& pos)
{
	// Before the menu and the question open: the list and the selection can change while they are open
	const std::vector<ImageId> imageIds = selectedImageIds();
	if (imageIds.empty())
		return;

	const QTreeWidgetItem* currentItem = ui->_imageList->currentItem();
	const ImageId clickedImageId = currentItem && currentItem->isSelected() ? imageIdOf(currentItem) : imageIds.front();

	const QPoint globalPos = ui->_imageList->viewport()->mapToGlobal(pos);

	QMenu menu;
	QAction * moveToTrash       = menu.addAction("Move to " + trashName());
	QAction * view              = menu.addAction("View");
	QAction * openInFileManager = menu.addAction(revealInFileManagerActionText());

	QAction * selectedItem = menu.exec(globalPos);
	if (selectedItem == moveToTrash)
	{
		if (QMessageBox::question(this, "Are you sure?", "Are you sure you want to move the selected image(s) to the " + trashName() + "?", QMessageBox::Ok | QMessageBox::Cancel) == QMessageBox::Ok)
			moveImagesToTrashInteractive(_wpChanger, imageIds, this);
	}
	else if (selectedItem == view)
	{
		if (_wpChanger.containsImage(clickedImageId))
			QDesktopServices::openUrl(QUrl::fromLocalFile(_wpChanger.image(clickedImageId).imageFilePath()));
	}
	else if (selectedItem == openInFileManager)
	{
		if (_wpChanger.containsImage(clickedImageId))
			// NoFollow: the list shows the folder of a link, not that of its target
			revealInFileManagerInteractive(_wpChanger.image(clickedImageId).imageFilePath(), this, LinkHandling::NoFollow);
	}
	else if (selectedItem)
	{
		assert_unconditional_r("Unhandled menu item activated");
	}
}

void MainWindow::openSettings()
{
	SettingsDialog().exec();
}

void MainWindow::displayImageInfo(const Image& img)
{
	ui->_filePathIndicator->setText(img.imageFileFolder());
	ui->_imageDimensionsIndicatorLabel->setText(QString("%1x%2").arg(img.params()._width).arg(img.params()._height));
	ui->_imageSizeIndicatorLabel->setText(QString("%1 KB").arg(img.params()._fileSize / 1024));
	ui->_wpModeComboBox->setCurrentIndex(ui->_wpModeComboBox->findData(int(displayModeOnThisSystem(img.stretchMode()))));
	ui->_wpModeComboBox->setEnabled(true);
}

bool MainWindow::saveImageListAs()
{
	QString filename = QFileDialog::getSaveFileName(this, "Choose the file you want to save the image list to", QString(), "WallpaperChanger image list file (*.wil)");
	if (filename.isEmpty())
		return false;

	if (!filename.endsWith(".wil", Qt::CaseInsensitive))
		filename.append(".wil");

	return saveImageListTo(filename);
}

bool MainWindow::saveImageList()
{
	return _currentListFileName.isEmpty() ? saveImageListAs() : saveImageListTo(_currentListFileName);
}

bool MainWindow::saveImageListTo(const QString& filename)
{
	if (!_wpChanger.saveList(filename))
	{
		QMessageBox::information(this, "Error saving image list", "Error occurred while trying to save image list. Try saving to another file or folder.");
		return false;
	}

	setCurrentListFile(filename);
	return true;
}

void MainWindow::loadImageList()
{
	const QString filename = QFileDialog::getOpenFileName(this, "Choose the file to load image list from", QString(), "WallpaperChanger image list file (*.wil)");
	if (!filename.isEmpty())
		openImageList(filename);
}

void MainWindow::openImageList(const QString& filename)
{
	if (!offerToSaveList())
		return;

	setStatusBarMessage("");
	const std::optional<size_t> numDamagedEntries = _wpChanger.loadList(filename);
	if (!numDamagedEntries)
	{
		QMessageBox::information(this, "Error loading image list", "Error occurred while trying to load image list. The file is inaccessible, corrupt, or was saved by a newer version of the app.");
		return;
	}

	setCurrentListFile(filename);
	if (*numDamagedEntries > 0)
		QMessageBox::warning(this, "Damaged image list", damagedEntriesMessage(*numDamagedEntries) + "\n\nSaving the list removes them from the file.");
}

void MainWindow::setCurrentListFile(const QString& filename)
{
	_currentListFileName = filename;
	CSettings().setValue(SETTINGS_IMAGE_LIST_FILE, _currentListFileName);
	updateWindowTitle();
}

// Switching
void MainWindow::nextWallpaper()
{
	_wpChanger.nextWallpaper();
}

void MainWindow::previousWallpaper()
{
	_wpChanger.previousWallpaper();
}

void MainWindow::stopSwitching()
{
	_wpChanger.stopSwitching();
}

void MainWindow::resumeSwitching()
{
	_wpChanger.startSwitching();
}

void MainWindow::trayIconActivated(QSystemTrayIcon::ActivationReason reason)
{
	if (reason == QSystemTrayIcon::DoubleClick || reason == QSystemTrayIcon::MiddleClick || reason == QSystemTrayIcon::Trigger)
		restoreWindow();
	else if (reason == QSystemTrayIcon::Context)
	{
		QMenu menu;
		menu.addAction(ui->actionNext_wallpaper);
		menu.addAction(ui->actionPrevious_Wallpaper);
		menu.addSeparator();
		menu.addAction(ui->actionDelete_Current_Wallpaper_From_Disk);
		menu.addSeparator();
		menu.addAction(ui->actionExit);

		menu.exec(_trayIcon.geometry().topLeft());
	}
}

void MainWindow::restoreWindow()
{
	show();
	setWindowState( (windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
	raise();
	activateWindow();
}

//Key pressed
void MainWindow::keyPressEvent(QKeyEvent *e)
{
	if (e->type() == QKeyEvent::KeyPress && ui->_imageList->hasFocus())
	{
		switch (e->key())
		{
		case Qt::Key_Delete: removeSelectedImages();
			break;
		default:
			QMainWindow::keyPressEvent(e);
		}
	}
}

void MainWindow::showDuplicateSearchProgress(size_t numFilesCompared, size_t numFiles)
{
	_progressBar.setValue(static_cast<int>(100 * numFilesCompared / numFiles));
	_progressBar.setFormat(QString("Comparing files (%1/%2)... %p%").arg(numFilesCompared).arg(numFiles));
	_progressBar.setVisible(true);
}

void MainWindow::setDuplicateSearchRunning(bool running)
{
	_cancelSearchButton.setVisible(running);
	ui->actionFind_duplicate_list_entries->setEnabled(!running); // Uses the same window: the result of the search would replace its contents
	if (!running)
		_progressBar.setVisible(false); // Shown by the first progress report
}

void MainWindow::removeSelectedImages()
{
	_wpChanger.removeImages(selectedImageIds());
}

std::vector<ImageId> MainWindow::selectedImageIds() const
{
	std::vector<ImageId> imageIds;
	for (const QTreeWidgetItem* item : ui->_imageList->selectedItems())
		imageIds.push_back(imageIdOf(item));
	return imageIds;
}

void MainWindow::updateWindowTitle()
{
	QString title = QApplication::applicationDisplayName();
	if (_wpChanger.isListModified())
		title.prepend("* ");
	if (!_currentListFileName.isEmpty())
		title = title % " - " % QFileInfo(_currentListFileName).fileName();

	setWindowTitle(title);
}

void MainWindow::listChanged()
{
	updateImageList(false);
}

// Image list was cleared
void MainWindow::listCleared()
{
	updateImageList(true);
}

void MainWindow::wallpaperChanged(ImageId id)
{
	_trayIcon.setToolTip(_wpChanger.image(id).imageFileName());
	for (const auto& [itemId, item] : _imageListWidgetItems)
		item->setCurrent(itemId == id);

	if (!isVisible())
		_scrollToWallpaperWhenShown = true;
	else if (_scrollToNewWallpaper)
		scrollListToImage(id);
}

void MainWindow::scrollListToImage(ImageId id)
{
	// scrollToItem() also scrolls horizontally, to the item's first column
	QScrollBar* horizontalScrollBar = ui->_imageList->horizontalScrollBar();
	const int horizontalPosition = horizontalScrollBar->value();
	ui->_imageList->scrollToItem(_imageListWidgetItems.at(id), QAbstractItemView::PositionAtCenter);
	horizontalScrollBar->setValue(horizontalPosition);
}

void MainWindow::timeToNextSwitch(size_t seconds)
{
	const int sec = seconds % 60;
	seconds -= sec;
	const int min = ( seconds / 60 ) % 60;
	seconds -= min * 60;
	const int hr = int (seconds / 3600);
	_statusBarTimeToSwitchLabel.setText(QString("%1:%2:%3").arg(hr, 2, 10, QChar('0') ).arg(min, 2, 10, QChar('0')).arg(sec, 2, 10, QChar('0')));
}

void MainWindow::switchingStateChanged(bool active)
{
	// Also needed if the state is the same: a click on the checked action has unchecked it
	ui->actionStart_switching->setChecked(active);
	_trayIcon.setIcon(active ? _switchingTrayIcon : _stoppedTrayIcon);
}
