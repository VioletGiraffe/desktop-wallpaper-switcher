#include "appfixture.h"
#include "settings.h"

DISABLE_COMPILER_WARNINGS
#include <QSettings>
RESTORE_COMPILER_WARNINGS

#include <optional>

namespace {

// The app switches from the start. The list has the images "a", which is current, "unsettable" and "b".
class CountdownFixture : public AppFixture
{
protected:
	CountdownFixture()
	{
		addImages({ "a", "unsettable", "b" });
		switchToNext(1);
		saveAsActiveList();
		QSettings().setValue(SETTINGS_START_SWITCHING_ON_STARTUP, true);
	}

	void restartAppWith(int interval, std::optional<int> savedSecondsLeft)
	{
		QSettings settings;
		settings.setValue(SETTINGS_INTERVAL, interval);
		if (savedSecondsLeft)
			settings.setValue(SETTINGS_TIME_TO_SWITCH, *savedSecondsLeft);
		else
			settings.remove(SETTINGS_TIME_TO_SWITCH);

		takeSetAttempts();
		restartApp();
	}

	static int savedSecondsLeft() { return QSettings().value(SETTINGS_TIME_TO_SWITCH, -1).toInt(); }
};

} // namespace

// Allows for the time the test has taken so far
static void checkSecondsLeft(int actual, int expected)
{
	CHECK(actual <= expected);
	CHECK(actual >= expected - 5);
}

TEST_CASE_METHOD(CountdownFixture, "The countdown continues after a restart", "[countdown][restart]")
{
	restartAppWith(3600, 1234);
	// Although the wallpaper is set again
	CHECK(takeSetAttempts() == QStringList{ "a" });
	checkSecondsLeft(changer().timeLeft(), 1234);
}

TEST_CASE_METHOD(CountdownFixture, "Without a saved countdown a full interval starts and is saved while it runs", "[countdown][restart]")
{
	restartAppWith(3600, {});
	checkSecondsLeft(changer().timeLeft(), 3600);
	REQUIRE(waitUntil([] { return savedSecondsLeft() >= 0; }));
	checkSecondsLeft(savedSecondsLeft(), 3600);
}

TEST_CASE_METHOD(CountdownFixture, "A saved countdown longer than the interval is shortened to it", "[countdown][restart]")
{
	restartAppWith(60, 1234);
	checkSecondsLeft(changer().timeLeft(), 60);
}

TEST_CASE_METHOD(CountdownFixture, "Loading a list does not restart the countdown", "[countdown][list]")
{
	restartAppWith(3600, 1234);
	CHECK(changer().loadList(path("active.wil")));
	checkSecondsLeft(changer().timeLeft(), 1234);
	CHECK_FALSE(changer().loadList(path("missing.wil")));
	checkSecondsLeft(changer().timeLeft(), 1234);
}

TEST_CASE_METHOD(CountdownFixture, "A longer interval extends the running countdown", "[countdown]")
{
	restartAppWith(3600, 1234);
	QSettings().setValue(SETTINGS_INTERVAL, 5000);
	checkSecondsLeft(changer().timeLeft(), 5000 - (3600 - 1234));
}

TEST_CASE_METHOD(CountdownFixture, "Another display mode for the current wallpaper is applied at once and does not restart the countdown", "[countdown][displaymode]")
{
	restartAppWith(3600, 1234);
	takeSetAttempts();

	changer().setStretchMode(indexOf("a"), FILL);
	CHECK(takeSetAttempts() == QStringList{ "a" });
	CHECK(lastDisplayMode() == FILL);
	checkSecondsLeft(changer().timeLeft(), 1234);

	// The same mode again, and another image
	changer().setStretchMode(indexOf("a"), FILL);
	changer().setStretchMode(indexOf("b"), TILED);
	CHECK(takeSetAttempts().isEmpty());
}

TEST_CASE_METHOD(CountdownFixture, "Setting a wallpaper or starting to switch begins a full interval", "[countdown]")
{
	restartAppWith(3600, 1234);
	SECTION("Setting a wallpaper")
	{
		changer().setWallpaper(indexOf("b"));
	}
	SECTION("Starting to switch")
	{
		action("actionStart_switching")->trigger();
	}
	checkSecondsLeft(changer().timeLeft(), 3600);
}

TEST_CASE_METHOD(CountdownFixture, "A finished countdown switches to the next image that can be set and starts over", "[countdown]")
{
	restartAppWith(3600, 1);
	REQUIRE(waitUntil([this] { return currentImage() == "b"; }));
	CHECK(takeSetAttempts() == QStringList{ "a", "unsettable", "b" });
	checkSecondsLeft(changer().timeLeft(), 3600);
	checkSecondsLeft(savedSecondsLeft(), 3600);
}
