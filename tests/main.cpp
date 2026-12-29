#include "3rdparty/catch2/catch_runner.h"
#include "assert/advanced_assert.h"
#include "compiler/compiler_warnings_control.h"
#include "theme.h"

DISABLE_COMPILER_WARNINGS
#include <QApplication>
#include <QDebug>
#include <QLoggingCategory>
#include <QSettings>
#include <QTemporaryDir>
RESTORE_COMPILER_WARNINGS

#include <cstdio>

int main(int argc, char* argv[])
{
	AdvancedAssert::setLoggingFunc([](const char* message) { qCritical() << message; });

	// The windows and dialogs that the tests open never appear on the screen
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
	QLoggingCategory::setFilterRules("*.debug=false");

	QApplication app(argc, argv);
	// Same as in the app's main()
	installTheme();
	QApplication::setQuitOnLastWindowClosed(false);

	// The app's settings on this computer stay untouched
	const QTemporaryDir settingsDirectory;
	if (!settingsDirectory.isValid())
	{
		std::fputs("Could not create a temporary directory for the settings\n", stderr);
		return 1;
	}
	QSettings::setDefaultFormat(QSettings::IniFormat);
	QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path());
	QApplication::setOrganizationName("WallpaperShufflerTests");
	QApplication::setApplicationName("WallpaperShufflerTests");

	return runCatchSession(argc, argv);
}
