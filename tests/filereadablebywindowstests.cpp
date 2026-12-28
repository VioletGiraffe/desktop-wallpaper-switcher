#include "appfixture.h"
#include "filereadablebywindows.h"

DISABLE_COMPILER_WARNINGS
#include <QColor>
#include <QColorSpace>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QPointF>
#include <QSize>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <cstdlib>
#include <utility>

// JPEG changes colours a little
static bool isSimilar(const QColor& a, const QColor& b)
{
	static constexpr int Tolerance = 8;
	return std::max({ std::abs(a.red() - b.red()), std::abs(a.green() - b.green()), std::abs(a.blue() - b.blue()) }) <= Tolerance;
}

namespace {

// The files here have PPM contents for a format that Windows cannot read: Qt writes and reads it without a plugin
class CopyFixture : public AppFixture
{
protected:
	// Creates an image file and returns its path
	QString createImage(const QString& fileName, const char* format, const QColor& color = Qt::darkCyan)
	{
		QImage image(64, 32, QImage::Format_ARGB32);
		image.fill(color);
		REQUIRE(image.save(path(fileName), format));
		return path(fileName);
	}

	// Smaller than the images, which must not matter unless they are too large to be copied
	static constexpr QSize SmallScreen{ 40, 20 };
	// In a folder that does not exist yet
	const QString copyPath = path("new folder/copy.jpg");
};

} // namespace

TEST_CASE_METHOD(CopyFixture, "An image that Windows can read is used without a copy", "[copy]")
{
	for (const auto& [fileName, format] : { std::pair{ "a.png", "PNG" }, std::pair{ "a.JPG", "JPG" }, std::pair{ "a.bmp", "BMP" } })
	{
		CAPTURE(fileName);
		const QString imagePath = createImage(fileName, format);
		CHECK(fileReadableByWindows(imagePath, copyPath, SmallScreen, FIT) == imagePath);
		CHECK_FALSE(QFile::exists(copyPath));
	}
}

TEST_CASE_METHOD(CopyFixture, "An image that Windows may not read is copied as JPEG", "[copy]")
{
	const auto [fileName, format] = GENERATE(table<const char*, const char*>({
		{ "a.ppm", "PPM" },
		{ "Another format than the extension says.jpg", "PPM" },
		{ "An extension that Windows does not know.ppm", "PNG" }
	}));
	CAPTURE(fileName);
	// Replaces the copy of the previous wallpaper
	REQUIRE(fileReadableByWindows(createImage("previous.ppm", "PPM", Qt::red), copyPath, SmallScreen, FIT) == copyPath);

	REQUIRE(fileReadableByWindows(createImage(fileName, format), copyPath, SmallScreen, FIT) == copyPath);
	CHECK(QImageReader::imageFormat(copyPath) == "jpeg");
	const QImage copy(copyPath);
	CHECK(copy.size() == QSize(64, 32));
	CHECK(isSimilar(copy.pixelColor(32, 16), Qt::darkCyan));
}

TEST_CASE_METHOD(CopyFixture, "The copy of an image named as a high resolution version is filled completely", "[copy]")
{
	REQUIRE(fileReadableByWindows(createImage("a@2x.ppm", "PPM"), copyPath, SmallScreen, FIT) == copyPath);
	const QImage copy(copyPath);
	CHECK(copy.size() == QSize(64, 32));
	CHECK(isSimilar(copy.pixelColor(63, 31), Qt::darkCyan));
}

TEST_CASE_METHOD(CopyFixture, "Transparent parts are black in the copy", "[copy]")
{
	REQUIRE(fileReadableByWindows(createImage("a.ppm", "PNG", QColor(255, 255, 255, 0)), copyPath, SmallScreen, FIT) == copyPath);
	CHECK(isSimilar(QImage(copyPath).pixelColor(32, 16), Qt::black));

	REQUIRE(fileReadableByWindows(createImage("a.ppm", "PNG", QColor(255, 255, 255, 128)), copyPath, SmallScreen, FIT) == copyPath);
	CHECK(isSimilar(QImage(copyPath).pixelColor(32, 16), QColor(128, 128, 128)));
}

TEST_CASE_METHOD(CopyFixture, "The colour profile stays in the copy", "[copy]")
{
	QImage image(8, 8, QImage::Format_RGB32);
	image.fill(Qt::darkCyan);
	image.setColorSpace(QColorSpace::DisplayP3);
	REQUIRE(image.save(path("a.ppm"), "PNG")); // PPM has no profiles
	REQUIRE(fileReadableByWindows(path("a.ppm"), copyPath, SmallScreen, FIT) == copyPath);
	CHECK(QImage(copyPath).colorSpace().primaries() == QColorSpace::Primaries::DciP3D65);
}

TEST_CASE_METHOD(CopyFixture, "A gray colour profile is applied to the copy", "[copy]")
{
	QImage image(8, 8, QImage::Format_Grayscale8);
	image.fill(QColor(100, 100, 100));
	image.setColorSpace(QColorSpace(QPointF(0.3127, 0.329), QColorSpace::TransferFunction::Gamma, 1.8f));
	REQUIRE(image.save(path("a.ppm"), "PNG"));
	REQUIRE(fileReadableByWindows(path("a.ppm"), copyPath, SmallScreen, FIT) == copyPath);
	CHECK(isSimilar(QImage(copyPath).pixelColor(4, 4), QColor(119, 119, 119))); // 100 at gamma 1.8 as sRGB
}

TEST_CASE_METHOD(CopyFixture, "Only an image with a side over 30000 pixels is scaled down", "[copy]")
{
	const auto [imageSize, displayMode, copySize] = GENERATE(table<QSize, WPOPTIONS, QSize>({
		{ QSize(30'000, 90), FIT, QSize(30'000, 90) },
		{ QSize(30'001, 90), CENTERED, QSize(3000, 8) },
		{ QSize(40'000, 100), FIT, QSize(3000, 7) },
		{ QSize(40'000, 100), FILL, QSize(20'000, 50) },
		{ QSize(40'000, 1), FIT, QSize(3000, 1) }
	}));
	CAPTURE(imageSize, displayMode);
	QImage image(imageSize, QImage::Format_RGB32);
	image.fill(Qt::darkCyan);
	REQUIRE(image.save(path("a.ppm"), "PNG")); // Qt can write but not read a PPM of this size

	REQUIRE(fileReadableByWindows(path("a.ppm"), copyPath, QSize(3000, 50), displayMode) == copyPath);
	const QImage copy(copyPath);
	CHECK(copy.size() == copySize);
	CHECK(isSimilar(copy.pixelColor(copy.width() - 1, copy.height() - 1), Qt::darkCyan));
}

TEST_CASE_METHOD(CopyFixture, "An SVG image is drawn at the size that it has on the screen", "[copy]")
{
	// Red on the left, transparent on the right. The edge is in the middle of a pixel, so it is only sharp if the image is drawn larger.
	QFile file(path("a.svg"));
	REQUIRE(file.open(QIODevice::WriteOnly));
	file.write(R"(<svg xmlns="http://www.w3.org/2000/svg" width="20" height="10"><rect width="10.5" height="10" fill="#ff0000"/></svg>)");
	file.close();

	const auto [displayMode, copySize] = GENERATE(table<WPOPTIONS, QSize>({
		{ FIT, QSize(400, 200) }, { FILL, QSize(600, 300) }, { STRETCHED, QSize(600, 300) }, { CENTERED, QSize(20, 10) }, { TILED, QSize(20, 10) }
	}));
	CAPTURE(displayMode);
	REQUIRE(fileReadableByWindows(path("a.svg"), copyPath, QSize(400, 300), displayMode) == copyPath);
	const QImage copy(copyPath);
	CHECK(copy.size() == copySize);
	if (displayMode == FIT)
	{
		// The edge is at 210. JPEG changes the colours only in the same block of 16 pixels, 208 to 223.
		CHECK(isSimilar(copy.pixelColor(200, 100), Qt::red));
		CHECK(isSimilar(copy.pixelColor(225, 100), Qt::black));
	}
}

TEST_CASE_METHOD(CopyFixture, "Failing to copy an image is reported", "[copy]")
{
	SECTION("The image cannot be read")
	{
		QFile file(path("a.ppm"));
		REQUIRE(file.open(QIODevice::WriteOnly));
		file.write("Not an image");
		file.close();
		CHECK(fileReadableByWindows(path("a.ppm"), copyPath, SmallScreen, FIT).isEmpty());
		CHECK(fileReadableByWindows(path("absent.ppm"), copyPath, SmallScreen, FIT).isEmpty());
		CHECK_FALSE(QFile::exists(copyPath));
	}
	SECTION("The copy cannot be saved")
	{
		REQUIRE(QDir().mkpath(copyPath)); // A folder has the name of the copy
		CHECK(fileReadableByWindows(createImage("a.ppm", "PPM"), copyPath, SmallScreen, FIT).isEmpty());
	}
}
