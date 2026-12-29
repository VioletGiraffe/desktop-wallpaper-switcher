#include "compiler/compiler_warnings_control.h"
#include "logger/scopedapplicationlog.h"

DISABLE_COMPILER_WARNINGS
#include <QApplication>
#include <QIcon>
#include <QImageReader>
RESTORE_COMPILER_WARNINGS

#include "mainwindow.h"
#include "settings.h"
#include "theme.h"
#include "wallpaperchanger.h"

int main(int argc, char *argv[])
{
	const ScopedApplicationLog applicationLogScope; // First: QApplication logs from its constructor to its destructor

	QApplication a(argc, argv);
	a.setOrganizationName("VGSoft");
	a.setApplicationName("Giraffe's Wallpaper Shuffler");
	a.setApplicationVersion(QT_STRINGIFY(WALLPAPER_SHUFFLER_VERSION));
	moveSettingsFromOldAppName();
	installTheme();
#ifndef Q_OS_MACOS // There it would replace the icon of the app's bundle in the Dock
	QApplication::setWindowIcon(QIcon(":/app-icon.ico"));
#endif

	// Up to 1073 megapixels, or half of that with 16 bits per channel. The default of 256 MB rejects images over 67 megapixels.
	QImageReader::setAllocationLimit(4096);

	// The app runs in the tray without visible windows
	QApplication::setQuitOnLastWindowClosed(false);

	WallpaperChanger wpChanger;
	MainWindow w(wpChanger);
	// The app starts in the tray, so the window is not shown.
	// winId() creates its native window: the app needs one to notice the system's shutdown, see MainWindow::closeEvent().
	w.winId();

	return a.exec();
}
