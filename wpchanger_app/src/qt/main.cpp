#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QApplication>
#include <QImageReader>
RESTORE_COMPILER_WARNINGS

#include "mainwindow.h"
#include "wallpaperchanger.h"

int main(int argc, char *argv[])
{
	QApplication a(argc, argv);
	a.setOrganizationName("VGSoft");
	a.setApplicationName("WPChanger");
	a.setApplicationVersion(QT_STRINGIFY(WALLPAPER_SWITCHER_VERSION));

	// No limit: the default of 256 MB rejects images over 67 megapixels
	QImageReader::setAllocationLimit(0);

	// The app runs in the tray without visible windows. Closing the main window quits it: see MainWindow::closeEvent().
	QApplication::setQuitOnLastWindowClosed(false);

	WallpaperChanger wpChanger;
	MainWindow w(wpChanger);
	w.loadGeometry();
	w.show();

	return a.exec();
}
