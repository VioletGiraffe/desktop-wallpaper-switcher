#include "desktopwallpaper.h"

#ifdef _WIN32

DISABLE_COMPILER_WARNINGS
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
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

// The image itself if Windows can read its format, otherwise a copy of it as BMP. Empty on failure.
static QString fileReadableByWindows(const QString& imagePath)
{
	static const QStringList readableFormats{ "bmp", "gif", "jfif", "jpeg", "jpg", "png", "tif", "tiff" };
	// The contents too: a file may have another format than its extension says, for example a downloaded .jpg that is a WebP
	if (readableFormats.contains(QFileInfo(imagePath).suffix(), Qt::CaseInsensitive)
		&& readableFormats.contains(QString::fromLatin1(QImageReader::imageFormat(imagePath))))
		return imagePath;

	const QImage image(imagePath);
	if (image.isNull())
		return {};

	QImage opaqueImage(image.size(), QImage::Format_RGB32); // BMP has no transparency
	opaqueImage.fill(Qt::black);
	// The target must be a rectangle: Qt loads files named *@2x with a pixel ratio of 2, and would draw them at half the size
	QPainter(&opaqueImage).drawImage(opaqueImage.rect(), image);

	// Not a temporary file: Windows may read it again later
	const QDir directory(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
	const QString copyPath = directory.filePath("Wallpaper.bmp");
	return directory.mkpath(".") && opaqueImage.save(copyPath) ? copyPath : QString();
}

bool setDesktopWallpaper(const QString& imagePath, WPOPTIONS displayMode)
{
	const QString filePath = fileReadableByWindows(imagePath);
	if (filePath.isEmpty())
		return false;

	{
		QSettings settings("HKEY_CURRENT_USER\\Control Panel\\Desktop", QSettings::NativeFormat);
		settings.setValue("TileWallpaper", displayMode == TILED ? "1" : "0");
		settings.setValue("WallpaperStyle", wallpaperStyle(displayMode));
	}

	const QString nativePath = QDir::toNativeSeparators(filePath);
	return SystemParametersInfoW(SPI_SETDESKWALLPAPER, 1, (void*)nativePath.utf16(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != FALSE;
}

#else

bool setDesktopWallpaper(const QString& /*imagePath*/, WPOPTIONS /*displayMode*/)
{
	return false;
}

#endif
