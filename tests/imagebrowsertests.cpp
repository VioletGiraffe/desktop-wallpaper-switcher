#include "appfixture.h"
#include "imagebrowserwindow.h"
#include "imagedeletion.h"

DISABLE_COMPILER_WARNINGS
#include <QCoreApplication>
#include <QFile>
#include <QListWidget>
#include <QScrollBar>
#include <QThread>
#include <QTreeWidget>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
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

	int numThumbnails()
	{
		int num = 0;
		for (int row = 0; row < tiles()->count(); ++row)
			num += tiles()->item(row)->icon().isNull() ? 0 : 1;
		return num;
	}

	bool waitForThumbnailsInView()
	{
		return waitUntil([this] {
			const std::vector<QListWidgetItem*> inView = tilesInView();
			return !inView.empty() && std::ranges::none_of(inView, [](const QListWidgetItem* tile) { return tile->icon().isNull(); });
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
	CHECK(waitUntil([this] { return numThumbnails() == 2; }));

	const QListWidgetItem* tall = tiles()->item(0);
	const QListWidgetItem* wide = tiles()->item(1);
	const QListWidgetItem* damaged = tiles()->item(2);
	CHECK(tall->icon().availableSizes().value(0) == QSize(75, 300));
	CHECK(wide->icon().availableSizes().value(0) == QSize(300, 75));
	CHECK(damaged->icon().isNull());
	CHECK(tiles()->visualItemRect(wide).size() == tiles()->visualItemRect(tall).size());
	CHECK(tiles()->visualItemRect(damaged).size() == tiles()->visualItemRect(tall).size());
}

TEST_CASE_METHOD(BrowserFixture, "The image browser only loads the thumbnails that come into view", "[browser]")
{
	addImages(numberedNames(60));
	openBrowser();
	CHECK(waitForThumbnailsInView());
	CHECK(numThumbnails() <= static_cast<int>(tilesInView().size()));

	tiles()->verticalScrollBar()->setValue(tiles()->verticalScrollBar()->maximum());
	CHECK(waitForThumbnailsInView());
	CHECK(numThumbnails() <= 30); // Two views of up to 12 tiles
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

	std::vector<qulonglong> ids;
	QStringList paths;
	for (const QListWidgetItem* tile : tilesInView())
	{
		ids.push_back(tile->data(Qt::UserRole).toULongLong());
		paths.push_back(changer().image(changer().indexByID(ids.back())).imageFilePath());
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
	CHECK(changer().deleteImagesFromDisk({ changer().image(1).id(), changer().image(2).id() }, DeletionMode::Permanent).empty());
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
	moveImagesToTrashInteractive(changer(), { 12345 }, &window());
	CHECK(dialogs.takeNumMessageBoxes() == 0);
	CHECK(listedImages() == QStringList{ "a" });
}

#ifdef Q_OS_WIN // Elsewhere an open file can be moved and deleted
TEST_CASE_METHOD(AppFixture, "Images that Trash does not take are deleted only after a question", "[deletion]")
{
	addImages({ "a", "b" });
	const std::vector<qulonglong> ids{ idOf("a") };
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
