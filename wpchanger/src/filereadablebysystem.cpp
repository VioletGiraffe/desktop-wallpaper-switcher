#include "filereadablebysystem.h"

DISABLE_COMPILER_WARNINGS
#include <QColorSpace>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QRgb>
#include <QScreen>
#include <QStringList>
RESTORE_COMPILER_WARNINGS

#include <cstddef>
#include <span>
#include <utility>

// The size at which the copy has to be read. Not valid if it is the image's own size.
static QSize scaledSizeOfCopy(QSize imageSize, bool isSvg, QSize screenSize, WPOPTIONS displayMode)
{
	static constexpr int MaxSide = 30'000; // The limit of JPEG is 65500
	const bool isTooLarge = imageSize.width() > MaxSide || imageSize.height() > MaxSide;
	// The system would enlarge the pixels of a small SVG in all modes except these two, which show images at their own size
	const bool isBlurryAtOwnSize = isSvg && displayMode != CENTERED && displayMode != TILED;
	if (imageSize.isEmpty() || (!isTooLarge && !isBlurryAtOwnSize))
		return {};

	const bool coversScreen = displayMode == FILL || displayMode == STRETCHED;
	const QSize sizeOnScreen = imageSize.scaled(screenSize, coversScreen ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
	const QSize largestSize = imageSize.scaled(MaxSide, MaxSide, Qt::KeepAspectRatio);
	return sizeOnScreen.boundedTo(largestSize).expandedTo({ 1, 1 });
}

// In RGB and without transparency, as if the image was on a black background
static QImage opaqueRgbImage(QImage image)
{
	// A gray or CMYK profile does not describe the RGB pixels of the copy
	if (image.colorSpace().colorModel() != QColorSpace::ColorModel::Rgb)
	{
		image.convertToColorSpace(QColorSpace::SRgb); // Changes nothing if there is no profile or Qt does not support it
		image.setColorSpace({});
	}

	// The premultiplied colours are already those on black, only the alpha is left to change
	image.convertTo(QImage::Format_ARGB32_Premultiplied);
	for (int y = 0; y < image.height(); ++y)
		for (QRgb& pixel : std::span{ reinterpret_cast<QRgb*>(image.scanLine(y)), static_cast<size_t>(image.width()) })
			pixel |= 0xff000000;
	return image;
}

QSize sizeCoveringEveryScreen()
{
	QSize size(1920, 1080); // There may be no screen while the monitors are off
	for (const QScreen* screen : QGuiApplication::screens())
		size = size.expandedTo(screen->size() * screen->devicePixelRatio());
	return size;
}

QString fileReadableBySystem(const QString& imagePath, const QString& copyPath, QSize screenSize, WPOPTIONS displayMode)
{
#ifdef Q_OS_MACOS
	static const QStringList readableFormats{ "bmp", "gif", "heic", "heif", "jpeg", "jpg", "png", "tif", "tiff" };
#else
	// Not WebP: without the optional WebP Image Extensions, setting such a wallpaper returns success but shows no picture
	static const QStringList readableFormats{ "bmp", "gif", "jfif", "jpeg", "jpg", "png", "tif", "tiff" };
#endif
	const QString format = QString::fromLatin1(QImageReader::imageFormat(imagePath));
	// The contents too: a file may have another format than its extension says, for example a downloaded .jpg that is a WebP
	if (readableFormats.contains(QFileInfo(imagePath).suffix(), Qt::CaseInsensitive) && readableFormats.contains(format))
		return imagePath;

	QImageReader reader(imagePath);
	reader.setScaledSize(scaledSizeOfCopy(reader.size(), format == "svg" || format == "svgz", screenSize, displayMode));
	QImage image = reader.read();
	if (image.isNull())
		return {};

	static constexpr int JpegQuality = 90;
	return QFileInfo(copyPath).dir().mkpath(".") && opaqueRgbImage(std::move(image)).save(copyPath, "JPG", JpegQuality) ? copyPath : QString();
}
