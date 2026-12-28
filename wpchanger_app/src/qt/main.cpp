#include "assert/advanced_assert.h"
#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QApplication>
#include <QDebug>
#include <QImageReader>
RESTORE_COMPILER_WARNINGS

#include "mainwindow.h"
#include "wallpaperchanger.h"

int main(int argc, char *argv[])
{
	AdvancedAssert::setLoggingFunc([](const char* message) { qCritical() << message; });

	QApplication a(argc, argv);
	a.setOrganizationName("VGSoft");
	a.setApplicationName("WPChanger");
	a.setApplicationVersion(QT_STRINGIFY(WALLPAPER_SWITCHER_VERSION));

	// No limit: the default of 256 MB rejects images over 67 megapixels
	QImageReader::setAllocationLimit(0);

	// The app runs in the tray without visible windows
	QApplication::setQuitOnLastWindowClosed(false);

	WallpaperChanger wpChanger;
	MainWindow w(wpChanger);
	w.loadGeometry();
	// The app starts in the tray, so the window is not shown.
	// winId() creates its native window: the app needs one to notice the system's shutdown, see MainWindow::closeEvent().
	w.winId();

	return a.exec();
}
