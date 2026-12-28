#include "appfixture.h"
#include "filereadablebywindows.h"

DISABLE_COMPILER_WARNINGS
#include <QColor>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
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
		CHECK(fileReadableByWindows(imagePath, copyPath) == imagePath);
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
	REQUIRE(fileReadableByWindows(createImage("previous.ppm", "PPM", Qt::red), copyPath) == copyPath);

	REQUIRE(fileReadableByWindows(createImage(fileName, format), copyPath) == copyPath);
	CHECK(QImageReader::imageFormat(copyPath) == "jpeg");
	const QImage copy(copyPath);
	CHECK(copy.size() == QSize(64, 32));
	CHECK(isSimilar(copy.pixelColor(32, 16), Qt::darkCyan));
}

TEST_CASE_METHOD(CopyFixture, "The copy of an image named as a high resolution version is filled completely", "[copy]")
{
	REQUIRE(fileReadableByWindows(createImage("a@2x.ppm", "PPM"), copyPath) == copyPath);
	const QImage copy(copyPath);
	CHECK(copy.size() == QSize(64, 32));
	CHECK(isSimilar(copy.pixelColor(63, 31), Qt::darkCyan));
}

TEST_CASE_METHOD(CopyFixture, "Transparent parts are black in the copy", "[copy]")
{
	REQUIRE(fileReadableByWindows(createImage("a.ppm", "PNG", QColor(255, 255, 255, 0)), copyPath) == copyPath);
	CHECK(isSimilar(QImage(copyPath).pixelColor(32, 16), Qt::black));

	REQUIRE(fileReadableByWindows(createImage("a.ppm", "PNG", QColor(255, 255, 255, 128)), copyPath) == copyPath);
	CHECK(isSimilar(QImage(copyPath).pixelColor(32, 16), QColor(128, 128, 128)));
}

TEST_CASE_METHOD(CopyFixture, "Failing to copy an image is reported", "[copy]")
{
	SECTION("The image cannot be read")
	{
		QFile file(path("a.ppm"));
		REQUIRE(file.open(QIODevice::WriteOnly));
		file.write("Not an image");
		file.close();
		CHECK(fileReadableByWindows(path("a.ppm"), copyPath).isEmpty());
		CHECK(fileReadableByWindows(path("absent.ppm"), copyPath).isEmpty());
		CHECK_FALSE(QFile::exists(copyPath));
	}
	SECTION("The copy cannot be saved")
	{
		REQUIRE(QDir().mkpath(copyPath)); // A folder has the name of the copy
		CHECK(fileReadableByWindows(createImage("a.ppm", "PPM"), copyPath).isEmpty());
	}
}
