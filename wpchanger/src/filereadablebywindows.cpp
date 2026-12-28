#include "filereadablebywindows.h"

DISABLE_COMPILER_WARNINGS
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QStringList>
RESTORE_COMPILER_WARNINGS

QString fileReadableByWindows(const QString& imagePath, const QString& copyPath)
{
	// Not WebP: without the optional WebP Image Extensions, setting such a wallpaper returns success but shows no picture
	static const QStringList readableFormats{ "bmp", "gif", "jfif", "jpeg", "jpg", "png", "tif", "tiff" };
	// The contents too: a file may have another format than its extension says, for example a downloaded .jpg that is a WebP
	if (readableFormats.contains(QFileInfo(imagePath).suffix(), Qt::CaseInsensitive)
		&& readableFormats.contains(QString::fromLatin1(QImageReader::imageFormat(imagePath))))
		return imagePath;

	const QImage image(imagePath);
	if (image.isNull())
		return {};

	QImage opaqueImage(image.size(), QImage::Format_RGB32); // JPEG has no transparency
	opaqueImage.fill(Qt::black);
	// The target must be a rectangle: Qt loads files named *@2x with a pixel ratio of 2, and would draw them at half the size
	QPainter(&opaqueImage).drawImage(opaqueImage.rect(), image);

	static constexpr int JpegQuality = 90;
	return QFileInfo(copyPath).dir().mkpath(".") && opaqueImage.save(copyPath, "JPG", JpegQuality) ? copyPath : QString();
}
