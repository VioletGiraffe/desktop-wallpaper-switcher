#include "desktopwallpaper.h"

#ifdef _WIN32

DISABLE_COMPILER_WARNINGS
#include <QDir>
#include <QSettings>
RESTORE_COMPILER_WARNINGS

#include <Windows.h>
#pragma comment(lib, "user32.lib")

bool setDesktopWallpaper(const QString& imagePath, WPOPTIONS displayMode)
{
	{
		QSettings settings("HKEY_CURRENT_USER\\Control Panel\\Desktop", QSettings::NativeFormat);
		if (settings.value("TileWallpaper", "0") != "0")
		{
			Sleep(100);
			settings.setValue("TileWallpaper", "0");
		}
		settings.setValue("WallpaperStyle", displayMode == CENTERED ? "0" : "6");
	}

	const QString nativePath = QDir::toNativeSeparators(imagePath);
	return SystemParametersInfoW(SPI_SETDESKWALLPAPER, 1, (void*)nativePath.utf16(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != FALSE;
}

#else

bool setDesktopWallpaper(const QString& /*imagePath*/, WPOPTIONS /*displayMode*/)
{
	return false;
}

#endif
