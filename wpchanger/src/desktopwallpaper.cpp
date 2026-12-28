#include "desktopwallpaper.h"

#ifdef _WIN32

DISABLE_COMPILER_WARNINGS
#include <QDir>
#include <QSettings>
RESTORE_COMPILER_WARNINGS

#include <Windows.h>
#pragma comment(lib, "user32.lib")

static QString wallpaperStyle(WPOPTIONS displayMode)
{
	switch (displayMode)
	{
	case CENTERED:
	case TILED: // Together with TileWallpaper
		return "0";
	case STRETCHED:
		return "2";
	case FILL:
		return "10";
	case FIT:
		break;
	}
	return "6";
}

bool setDesktopWallpaper(const QString& imagePath, WPOPTIONS displayMode)
{
	{
		QSettings settings("HKEY_CURRENT_USER\\Control Panel\\Desktop", QSettings::NativeFormat);
		settings.setValue("TileWallpaper", displayMode == TILED ? "1" : "0");
		settings.setValue("WallpaperStyle", wallpaperStyle(displayMode));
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
