#include "appfixture.h"
#include "settings.h"
#include "settingsdialog.h"

DISABLE_COMPILER_WARNINGS
#include <QApplication>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTimer>
RESTORE_COMPILER_WARNINGS

static QStringList connectionWarnings;

// True if the app quit
static bool triggerExit(QAction* exitAction)
{
	static constexpr int StillRunning = 77;

	QTimer stillRunningTimer;
	QObject::connect(&stillRunningTimer, &QTimer::timeout, qApp, [] { QCoreApplication::exit(StillRunning); });
	QTimer::singleShot(0, exitAction, [&] {
		exitAction->trigger();
		stillRunningTimer.start(200);
	});
	return QApplication::exec() != StillRunning;
}

TEST_CASE_METHOD(AppFixture, "Every signal connection of the main window resolves", "[window]")
{
	connectionWarnings.clear();
	const QtMessageHandler previousHandler = qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& message) {
		if (message.contains("QObject::connect"))
			connectionWarnings.push_back(message);
	});
	restartApp();
	qInstallMessageHandler(previousHandler);

	CHECK(connectionWarnings == QStringList{});
}

TEST_CASE_METHOD(AppFixture, "The main window hides in the tray at the start and stays open when shown again", "[window]")
{
	window().show();
	CHECK(waitUntil([this] { return !window().isVisible(); }));

	window().show();
	QCoreApplication::processEvents();
	CHECK(window().isVisible());
}

TEST_CASE_METHOD(AppFixture, "Exit without unsaved changes quits without a question", "[window][exit]")
{
	CHECK(triggerExit(action("actionExit")));
	CHECK(dialogs.takeNumMessageBoxes() == 0);
	CHECK(QSettings().contains(SETTINGS_WINDOW_GEOMETRY));
}

TEST_CASE_METHOD(AppFixture, "Exit asks once about unsaved changes", "[window][exit]")
{
	const bool windowVisible = GENERATE(false, true);
	CAPTURE(windowVisible);
	if (windowVisible)
	{
		window().show();
		REQUIRE(waitUntil([this] { return !window().isVisible(); }));
		window().show();
	}
	addImages({ "a" });

	// Each section triggers Exit once: a window that has been closed does not get another close event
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
