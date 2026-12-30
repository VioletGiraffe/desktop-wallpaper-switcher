#include "appfixture.h"
#include "settings.h"

DISABLE_COMPILER_WARNINGS
#include <QAction>
#include <QColor>
#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <QSettings>
#include <QSystemTrayIcon>
RESTORE_COMPILER_WARNINGS

TEST_CASE_METHOD(AppFixture, "Switching in order goes through the list and starts over", "[switching]")
{
	addImages({ "a", "b", "c" });
	CHECK(switchToNext(4) == QStringList{ "a", "b", "c", "a" });
	CHECK(takeSetAttempts() == QStringList{ "a", "b", "c", "a" });
}

TEST_CASE_METHOD(AppFixture, "An empty list has nothing to switch to", "[switching]")
{
	CHECK(changer().nextWallpaper());
	changer().previousWallpaper();
	CHECK(currentImage().isEmpty());
	CHECK(takeSetAttempts().isEmpty());
}

TEST_CASE_METHOD(AppFixture, "List changes keep the current wallpaper and the place in the order", "[switching]")
{
	addImages({ "a", "b", "c" });
	switchToNext(2);

	addImages({ "d" });
	CHECK(currentImage() == "b");
	CHECK(highlightedImages() == QStringList{ "b" });

	removeImages({ "a" });
	CHECK(currentImage() == "b");
	CHECK(highlightedImages() == QStringList{ "b" });
	CHECK(switchToNext(3) == QStringList{ "c", "d", "b" });
}

TEST_CASE_METHOD(AppFixture, "After the current image is removed switching continues with the one after it", "[switching]")
{
	addImages({ "a", "b", "c", "d", "e", "f" });
	switchToNext(2);

	removeImages({ "b" });
	CHECK(currentImage().isEmpty());
	CHECK(highlightedImages().isEmpty());
	CHECK(switchToNext(1) == QStringList{ "c" });

	removeImages({ "e", "c", "d" }); // The user can select them in any order
	CHECK(switchToNext(1) == QStringList{ "f" });

	removeImages({ "f" });
	CHECK(switchToNext(1) == QStringList{ "a" });
}

TEST_CASE_METHOD(AppFixture, "Switching in order moves past images that cannot be set", "[switching]")
{
	addImages({ "a", "unsettable1", "unsettable2", "b" });
	CHECK(changer().nextWallpaper());

	CHECK_FALSE(changer().nextWallpaper());
	CHECK(currentImage() == "a");
	CHECK_FALSE(changer().nextWallpaper());
	CHECK(changer().nextWallpaper());
	CHECK(currentImage() == "b");
	CHECK(takeSetAttempts() == QStringList{ "a", "unsettable1", "unsettable2", "b" });

	changer().previousWallpaper();
	CHECK(takeSetAttempts() == QStringList{ "unsettable2" });
	CHECK(currentImage() == "b");
}

TEST_CASE_METHOD(AppFixture, "List changes keep the place in the history", "[switching]")
{
	addImages({ "a", "b", "c", "d", "e" });
	switchToNext(5);
	changer().previousWallpaper();
	changer().previousWallpaper();
	REQUIRE(currentImage() == "c");

	addImages({ "f" });
	changer().previousWallpaper();
	CHECK(currentImage() == "b");
	CHECK(switchToNext(2) == QStringList{ "c", "d" });

	removeImages({ "a" });
	changer().previousWallpaper();
	CHECK(currentImage() == "c");

	removeImages({ "c" });
	// Continues in order at the end of the history
	CHECK(switchToNext(3) == QStringList{ "d", "e", "f" });
}

TEST_CASE_METHOD(AppFixture, "Another display mode for the current wallpaper keeps the place in the history", "[switching][displaymode]")
{
	addImages({ "a", "b", "c", "d" });
	switchToNext(3);
	changer().previousWallpaper();
	REQUIRE(currentImage() == "b");

	changer().setStretchMode(idOf("b"), FILL);
	CHECK(currentImage() == "b");
	changer().previousWallpaper();
	CHECK(currentImage() == "a");
	CHECK(switchToNext(3) == QStringList{ "b", "c", "d" });
}

TEST_CASE_METHOD(AppFixture, "The main window's actions work right after the list has changed", "[switching]")
{
	addImages({ "a", "b" });
	switchToNext(1);
	addImages({ "c" });

	action("actionRemove_Current_Image_from_List")->trigger();
	CHECK(listedImages() == QStringList{ "b", "c" });
	action("actionNext_wallpaper")->trigger();
	CHECK(currentImage() == "b");
	action("actionNext_wallpaper")->trigger();
	CHECK(currentImage() == "c");
	action("actionPrevious_Wallpaper")->trigger();
	CHECK(currentImage() == "b");
}

TEST_CASE_METHOD(AppFixture, "A restart sets the same wallpaper and continues after it", "[switching][restart]")
{
	addImages({ "a", "b", "c", "d" });
	switchToNext(3);
	// Moves the current image to another place in the list
	removeImages({ "a" });
	saveAsActiveList();
	takeSetAttempts();

	restartApp();
	CHECK(takeSetAttempts() == QStringList{ "c" });
	CHECK(currentImage() == "c");
	CHECK(switchToNext(1) == QStringList{ "d" });
}

TEST_CASE_METHOD(AppFixture, "After a restart the order continues after a removed current image", "[switching][restart]")
{
	addImages({ "a", "b", "c" });
	saveAsActiveList();
	switchToNext(2);
	removeImages({ "b" });
	takeSetAttempts();

	SECTION("The changed list was saved")
	{
		saveAsActiveList();
	}
	SECTION("The changed list was not saved")
	{
	}

	restartApp();
	CHECK(currentImage().isEmpty());
	CHECK(takeSetAttempts().isEmpty());
	CHECK(switchToNext(1) == QStringList{ "c" });
}

TEST_CASE_METHOD(AppFixture, "After a restart the order continues with an image added after the last one was removed", "[switching][restart]")
{
	addImages({ "a", "b" });
	switchToNext(2);
	removeImages({ "b" });
	addImages({ "c" });
	saveAsActiveList();

	restartApp();
	CHECK(switchToNext(1) == QStringList{ "c" });
}

TEST_CASE_METHOD(AppFixture, "Loading a list keeps the current wallpaper if the list has it", "[switching][list]")
{
	addImages({ "a", "b", "c", "d" });
	REQUIRE(changer().saveList(path("full.wil")));
	switchToNext(2);
	takeSetAttempts();

	SECTION("The same list")
	{
		REQUIRE(changer().loadList(path("full.wil")));
		CHECK(currentImage() == "b");
		CHECK(highlightedImages() == QStringList{ "b" });
		CHECK(takeSetAttempts().isEmpty());
		CHECK(switchToNext(1) == QStringList{ "c" });
		changer().previousWallpaper();
		CHECK(currentImage() == "b");
	}
	SECTION("Another list with the image at another place")
	{
		removeImages({ "a" });
		REQUIRE(currentImage() == "b");
		REQUIRE(changer().loadList(path("full.wil")));
		CHECK(currentImage() == "b");
		CHECK(takeSetAttempts().isEmpty());
		CHECK(switchToNext(1) == QStringList{ "c" });
	}
	SECTION("A file that cannot be opened")
	{
		CHECK_FALSE(changer().loadList(path("missing.wil")));
		CHECK(currentImage() == "b");
		CHECK(listedImages() == QStringList{ "a", "b", "c", "d" });
	}
}

TEST_CASE_METHOD(AppFixture, "Switching starts with the first image of a list that has neither the saved current image nor the next one", "[switching][list]")
{
	addImages({ "a", "b" });
	REQUIRE(changer().saveList(path("list.wil")));
	removeImages({ "a", "b" }); // Nothing is current or next any more
	REQUIRE(changer().loadList(path("list.wil")));

	addImages({ "c" });
	CHECK(switchToNext(3) == QStringList{ "a", "b", "c" });
}

TEST_CASE_METHOD(AppFixture, "Random switching goes back through the history", "[switching]")
{
	QSettings().setValue(SETTINGS_RANDOMIZE, true);
	addImages({ "a", "b", "c", "d", "e", "f", "g", "h" });

	// Until two different images follow each other
	QString previous, current;
	REQUIRE(waitUntil([&] {
		previous = current;
		current = switchToNext(1).front();
		return !previous.isEmpty() && previous != current;
	}));

	changer().previousWallpaper();
	CHECK(currentImage() == previous);
	CHECK(switchToNext(1) == QStringList{ current });
}

TEST_CASE_METHOD(AppFixture, "The Start Switching action is checked while the app switches", "[switching][window]")
{
	const auto start = [this] { return window().findChild<QAction*>("actionStart_switching"); };
	QAction* stop = window().findChild<QAction*>("actionStop_Switching");
	CHECK_FALSE(start()->isChecked());

	start()->trigger();
	CHECK(start()->isChecked());
	start()->trigger();
	CHECK(start()->isChecked());

	stop->trigger();
	CHECK_FALSE(start()->isChecked());
	stop->trigger();
	CHECK_FALSE(start()->isChecked());

	addImages({ "a" });
	saveAsActiveList();
	QSettings().setValue(SETTINGS_START_SWITCHING_ON_STARTUP, true);
	restartApp();
	CHECK(start()->isChecked());
}

// Must also hold with the environment variable QT_SCALE_FACTOR set to 1.25, 1.5, 1.75 or 2
TEST_CASE_METHOD(AppFixture, "The tray icon has the size of the tray and is gray while the app does not switch", "[switching][window][tray]")
{
	const int size = qRound(16 * window().devicePixelRatioF());
	const auto numColoredPixels = [this, size] {
		// The same call as in Qt's code for the Windows tray
		const QImage pixels = window().findChild<QSystemTrayIcon*>()->icon().pixmap(QSize(size, size)).toImage();
		REQUIRE(pixels.size() == QSize(size, size));
		int numColored = 0;
		for (int y = 0; y < size; ++y)
			for (int x = 0; x < size; ++x)
				if (pixels.pixelColor(x, y).alpha() == 255 && pixels.pixelColor(x, y).hsvSaturation() > 50)
					++numColored;
		return numColored;
	};

	CHECK(numColoredPixels() == 0);
	changer().startSwitching();
	CHECK(numColoredPixels() > size * size / 2);
	changer().stopSwitching();
	CHECK(numColoredPixels() == 0);
}
