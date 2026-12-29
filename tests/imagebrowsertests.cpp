#include "appfixture.h"
#include "imagebrowserwindow.h"
#include "imagedeletion.h"
#include "utils/filemanager.h"

DISABLE_COMPILER_WARNINGS
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QItemSelectionModel>
#include <QListWidget>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QScreen>
#include <QScrollBar>
#include <QSize>
#include <QStyle>
#include <QThread>
#include <QTreeWidget>
#include <QWidget>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <vector>

namespace {

class BrowserFixture : public AppFixture
{
protected:
	BrowserFixture()
	{
		_browser->resize(700, 500);
		REQUIRE(tiles());
	}

	void openBrowser()
	{
		_browser->show();
		QCoreApplication::processEvents();
	}

	// Without processing events, so that no thumbnail arrives
	void showBrowser() { _browser->show(); }
	void closeBrowser() { _browser->close(); }
	void destroyBrowser() { _browser.reset(); }

	QListWidget* tiles() { return _browser->findChild<QListWidget*>("_thumbnailBrowser"); }

	std::vector<QListWidgetItem*> tilesInView()
	{
		std::vector<QListWidgetItem*> inView;
		for (int row = 0; row < tiles()->count(); ++row)
			if (tiles()->viewport()->rect().intersects(tiles()->visualItemRect(tiles()->item(row))))
				inView.push_back(tiles()->item(row));
		return inView;
	}

	// The area of the thumbnail in the tile, as painted on the screen
	QImage paintedThumbnailArea(const QListWidgetItem* tile)
	{
		const QRect tileRect = tiles()->visualItemRect(tile);
		const QSize areaSize = tiles()->iconSize();
		const QPoint offset((tileRect.width() - areaSize.width()) / 2, tiles()->style()->pixelMetric(QStyle::PM_FocusFrameVMargin, nullptr, tiles()));
		return tiles()->viewport()->grab(QRect(tileRect.topLeft() + offset, areaSize)).toImage().convertToFormat(QImage::Format_RGB32);
	}

	// AppFixture::addImages() creates images of this colour
	bool showsThumbnail(const QListWidgetItem* tile, QColor color = Qt::darkCyan)
	{
		const QImage area = paintedThumbnailArea(tile);
		return area.pixelColor(area.width() / 2, area.height() / 2) == color;
	}

	// The pixels already in the window: grab() would paint the tile again. Only works on the offscreen platform.
	bool showsThumbnailWithoutRepaint(const QListWidgetItem* tile)
	{
		const QPoint center = tiles()->viewport()->mapTo(_browser.get(), tiles()->visualItemRect(tile).center());
		const QImage windowPixels = _browser->screen()->grabWindow(_browser->winId()).toImage();
		return windowPixels.pixelColor((QPointF(center) * _browser->devicePixelRatioF()).toPoint()) == QColor(Qt::darkCyan);
	}

	bool showsText(const QListWidgetItem* tile)
	{
		// Without its edges, which a thumbnail may not cover completely. What remains has a single color if there is no text.
		const QImage area = paintedThumbnailArea(tile);
		const QRect inner = area.rect().adjusted(4, 4, -4, -4);
		const int backgroundLightness = area.pixelColor(inner.topLeft()).lightness();
		for (int y = inner.top(); y <= inner.bottom(); ++y)
			for (int x = inner.left(); x <= inner.right(); ++x)
				if (std::abs(area.pixelColor(x, y).lightness() - backgroundLightness) > 80)
					return true;
		return false;
	}

	// The tiles whose thumbnails are in view at least by half
	std::vector<QListWidgetItem*> thumbnailsInView()
	{
		std::vector<QListWidgetItem*> inView = tilesInView();
		std::erase_if(inView, [this](const QListWidgetItem* tile) { return !tiles()->viewport()->rect().contains(tiles()->visualItemRect(tile).center()); });
		return inView;
	}

	bool waitForThumbnailsInView(QColor color = Qt::darkCyan)
	{
		return waitUntil([this, color] {
			const std::vector<QListWidgetItem*> inView = thumbnailsInView();
			return !inView.empty() && std::ranges::all_of(inView, [this, color](const QListWidgetItem* tile) { return showsThumbnail(tile, color); });
		});
	}

	int numRowsInMainWindow() { return window().findChild<QTreeWidget*>("_imageList")->topLevelItemCount(); }

private:
	std::unique_ptr<ImageBrowserWindow> _browser = std::make_unique<ImageBrowserWindow>(changer());
};

} // namespace

static QStringList numberedNames(int count)
{
	QStringList names;
	for (int i = 0; i < count; ++i)
		names.push_back(QString("image%1").arg(i));
	return names;
}

TEST_CASE_METHOD(BrowserFixture, "The image browser has a tile of the same size for every image file", "[browser]")
{
	addImages({ "tall" }, QSize(100, 400));
	addImages({ "wide" }, QSize(400, 100));
	addImages({ "damaged", "missing" }, QSize(100, 100));
	REQUIRE(QFile::resize(imagePath("damaged"), 60)); // Only the header is left
	REQUIRE(QFile::remove(imagePath("missing")));

	openBrowser();
	REQUIRE(tiles()->count() == 3);
	const QListWidgetItem* tall = tiles()->item(0);
	const QListWidgetItem* wide = tiles()->item(1);
	const QListWidgetItem* damaged = tiles()->item(2);
	CHECK(waitUntil([&] { return showsThumbnail(tall) && showsThumbnail(wide) && !showsText(damaged); }));

	const QImage tallArea = paintedThumbnailArea(tall);
	CHECK(tallArea.pixelColor(tallArea.width() / 2, 4) == QColor(Qt::darkCyan));
	CHECK(tallArea.pixelColor(4, tallArea.height() / 2) != QColor(Qt::darkCyan));
	const QImage wideArea = paintedThumbnailArea(wide);
	CHECK(wideArea.pixelColor(4, wideArea.height() / 2) == QColor(Qt::darkCyan));
	CHECK(wideArea.pixelColor(wideArea.width() / 2, 4) != QColor(Qt::darkCyan));
	CHECK_FALSE(showsThumbnail(damaged));
	CHECK(tiles()->visualItemRect(wide).size() == tiles()->visualItemRect(tall).size());
	CHECK(tiles()->visualItemRect(damaged).size() == tiles()->visualItemRect(tall).size());
}

TEST_CASE_METHOD(BrowserFixture, "The image browser only loads the thumbnails that come into view", "[browser]")
{
	addImages(numberedNames(60));
	openBrowser();
	CHECK(waitForThumbnailsInView());

	// The thumbnails that are only loaded from now on are red
	QImage red(8, 8, QImage::Format_RGB32);
	red.fill(Qt::red);
	for (size_t i = 0; i < changer().numImages(); ++i)
		REQUIRE(red.save(imageAt(i).imageFilePath()));

	tiles()->verticalScrollBar()->setValue(tiles()->verticalScrollBar()->maximum());
	CHECK(waitForThumbnailsInView(Qt::red));
	// Those loaded before are kept
	tiles()->verticalScrollBar()->setValue(0);
	for (const QListWidgetItem* tile : thumbnailsInView())
		CHECK(showsThumbnail(tile));

	closeBrowser();
	openBrowser();
	CHECK(waitForThumbnailsInView(Qt::red));
}

TEST_CASE_METHOD(BrowserFixture, "The image browser shows a text while it loads a thumbnail", "[browser]")
{
	addImages({ "a" });
	showBrowser();
	REQUIRE(tiles()->count() == 1);
	CHECK(showsText(tiles()->item(0)));
	CHECK(waitForThumbnailsInView());
	CHECK_FALSE(showsText(tiles()->item(0)));
}

TEST_CASE_METHOD(BrowserFixture, "The image browser repaints a tile when its thumbnail is decoded", "[browser]")
{
	addImages({ "a" });
	openBrowser();
	CHECK(waitUntil([&] { return showsThumbnailWithoutRepaint(tiles()->item(0)); }));
}

TEST_CASE_METHOD(BrowserFixture, "The image browser tints the thumbnails of selected tiles", "[browser]")
{
	addImages({ "a", "b" });
	openBrowser();
	REQUIRE(waitForThumbnailsInView());

	tiles()->item(0)->setSelected(true);
	CHECK_FALSE(showsThumbnail(tiles()->item(0))); // The color is not that of the image
	CHECK(showsThumbnail(tiles()->item(1)));

	tiles()->clearSelection();
	CHECK(showsThumbnail(tiles()->item(0)));
}

// Also holds with the environment variable QT_SCALE_FACTOR set to 1.25, 1.5, 1.75 or 2: the sizes are multiples of 4 for this reason
TEST_CASE_METHOD(BrowserFixture, "The image browser copies an image that has the size of a thumbnail to the screen pixel by pixel", "[browser]")
{
	const double pixelRatio = window().devicePixelRatioF();
	const auto [fileName, thumbnailSize, imageSize] = GENERATE(table<const char*, int, QSize>({
		{ "wide.png", 200, QSize(200, 112) }, { "square@2x.png", 200, QSize(200, 200) }, { "tall.png", 300, QSize(168, 300) }
	}));
	CAPTURE(fileName, pixelRatio);
	const QImage image = noise(imageSize * pixelRatio, 1);
	REQUIRE(image.save(path(fileName)));
	REQUIRE(changer().addImage(path(fileName)));

	openBrowser();
	// After a zoom, the thumbnail is decoded again in its new size
	tiles()->setIconSize(QSize(thumbnailSize, thumbnailSize));
	QCoreApplication::processEvents();
	CHECK(waitUntil([&] {
		const QImage area = paintedThumbnailArea(tiles()->item(0));
		// Next to the center, whose exact place depends on rounding
		const QPoint center((area.width() - image.width()) / 2, (area.height() - image.height()) / 2);
		for (int y = center.y() - 3; y <= center.y() + 3; ++y)
			for (int x = center.x() - 3; x <= center.x() + 3; ++x)
			{
				const QRect overlap = area.rect().intersected(image.rect().translated(x, y));
				if (area.copy(overlap) == image.copy(overlap.translated(-x, -y)))
					return true;
			}
		return false;
	}));
}

TEST_CASE_METHOD(BrowserFixture, "The image browser's menu works on the clicked image when several are selected", "[browser]")
{
	REQUIRE(QDir().mkpath(path("folder")));
	addImages({ "a", "folder/b" });
	openBrowser();
	REQUIRE(waitForThumbnailsInView()); // No decoding thread has a file open that would prevent deleting its folder
	tiles()->item(0)->setSelected(true);
	tiles()->setCurrentItem(tiles()->item(1), QItemSelectionModel::Select);
	REQUIRE(tiles()->selectedItems().size() == 2);

	SECTION("Set as Wallpaper")
	{
		chooseInNextMenu("Set as Wallpaper");
		emit tiles()->customContextMenuRequested(QPoint(5, 5));
		CHECK(currentImage() == "b");
	}
	SECTION("Open in Explorer reports a folder that no longer exists")
	{
		REQUIRE(QDir(path("folder")).removeRecursively());
		chooseInNextMenu(revealInFileManagerActionText());
		dialogs.answer({ QMessageBox::Ok });
		emit tiles()->customContextMenuRequested(QPoint(5, 5));
		CHECK(dialogs.takeNumMessageBoxes() == 1);
	}
}

TEST_CASE_METHOD(BrowserFixture, "The image browser has tiles only while it is open", "[browser]")
{
	addImages(numberedNames(10), QSize(1000, 1000));
	// Also closes it while thumbnails are being decoded
	for (int i = 0; i < 5; ++i)
	{
		openBrowser();
		CHECK(tiles()->count() == 10);
		closeBrowser();
		CHECK(tiles()->count() == 0);
	}

	openBrowser();
	CHECK(waitForThumbnailsInView());
}

TEST_CASE_METHOD(BrowserFixture, "Destroying the image browser while it decodes is safe", "[browser]")
{
	addImages(numberedNames(10), QSize(1000, 1000));
	openBrowser();
	destroyBrowser();
	QCoreApplication::processEvents();
	SUCCEED();
}

TEST_CASE_METHOD(BrowserFixture, "Image files are deleted while the image browser decodes them", "[browser][deletion]")
{
	// Large, so that the files are still being read when the deletion starts
	addImages(numberedNames(20), QSize(4000, 4000));
	openBrowser();
	QThread::msleep(20); // Until the decoding threads have opened the files

	std::vector<ImageId> ids;
	QStringList paths;
	for (const QListWidgetItem* tile : tilesInView())
	{
		ids.push_back(tile->data(Qt::UserRole).value<ImageId>());
		paths.push_back(changer().image(ids.back()).imageFilePath());
	}
	REQUIRE(ids.size() > 1);
	REQUIRE(ids.size() < 20);

	CHECK(changer().deleteImagesFromDisk(ids, DeletionMode::Permanent).empty());
	for (const QString& filePath : paths)
		CHECK_FALSE(QFile::exists(filePath));
	const int numLeft = 20 - static_cast<int>(ids.size());
	CHECK(changer().numImages() == static_cast<size_t>(numLeft));
	CHECK(tiles()->count() == numLeft);
	CHECK(numRowsInMainWindow() == numLeft);
	CHECK(waitForThumbnailsInView());
}

TEST_CASE_METHOD(AppFixture, "Both entries of a file listed twice are removed with the file", "[deletion]")
{
	addImages({ "a", "twice", "twice" });
	CHECK(changer().deleteImagesFromDisk({ idAt(1), idAt(2) }, DeletionMode::Permanent).empty());
	CHECK(listedImages() == QStringList{ "a" });
}

TEST_CASE_METHOD(AppFixture, "Moving images with missing files to Trash reports them and keeps them in the list", "[deletion]")
{
	addImages({ "a", "b" });
	REQUIRE(QFile::remove(imagePath("a")));

	dialogs.answer({ QMessageBox::Ok });
	moveImagesToTrashInteractive(changer(), { idOf("a") }, &window());
	CHECK(dialogs.takeNumMessageBoxes() == 1);
	CHECK(listedImages() == QStringList{ "a", "b" });
}

TEST_CASE_METHOD(AppFixture, "Moving an image that has left the list to Trash does nothing", "[deletion]")
{
	addImages({ "a" });
	moveImagesToTrashInteractive(changer(), { ImageId{ 12345 } }, &window());
	CHECK(dialogs.takeNumMessageBoxes() == 0);
	CHECK(listedImages() == QStringList{ "a" });
}

#ifdef Q_OS_WIN // Elsewhere an open file can be moved and deleted
TEST_CASE_METHOD(AppFixture, "Images that Trash does not take are deleted only after a question", "[deletion]")
{
	addImages({ "a", "b" });
	const std::vector<ImageId> ids{ idOf("a") };
	QFile openFile(imagePath("a"));
	REQUIRE(openFile.open(QIODevice::ReadOnly));

	SECTION("No keeps the file")
	{
		dialogs.answer({ QMessageBox::No });
		moveImagesToTrashInteractive(changer(), ids, &window());
		CHECK(dialogs.takeNumMessageBoxes() == 1);
	}
	SECTION("A file that cannot be deleted either is reported")
	{
		dialogs.answer({ QMessageBox::Yes, QMessageBox::Ok });
		moveImagesToTrashInteractive(changer(), ids, &window());
		CHECK(dialogs.takeNumMessageBoxes() == 2);
	}
	SECTION("Files that are missing get their own message")
	{
		REQUIRE(QFile::remove(imagePath("b")));
		dialogs.answer({ QMessageBox::Ok, QMessageBox::No });
		moveImagesToTrashInteractive(changer(), { idOf("a"), idOf("b") }, &window());
		CHECK(dialogs.takeNumMessageBoxes() == 2);
	}

	CHECK(QFile::exists(imagePath("a")));
	CHECK(listedImages() == QStringList{ "a", "b" });
}
#endif
