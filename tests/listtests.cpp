#include "appfixture.h"
#include "settings.h"

DISABLE_COMPILER_WARNINGS
#include <QByteArray>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QRegularExpression>
#include <QSettings>
#include <QTreeWidget>
RESTORE_COMPILER_WARNINGS

#include <utility>
#include <vector>

namespace {

class ListFixture : public AppFixture
{
protected:
	// Through the main window's Save action, so that its title shows the file
	void saveListInWindow(const QString& fileName)
	{
		dialogs.chooseFile(path(fileName));
		action("actionSave_Image_List_As")->trigger();
		REQUIRE_FALSE(changer().isListModified());
	}

	void writeFile(const QString& fileName, const QByteArray& contents)
	{
		QFile file(path(fileName));
		REQUIRE(file.open(QIODevice::WriteOnly));
		REQUIRE(file.write(contents) == contents.size());
	}

	QByteArray readFile(const QString& fileName)
	{
		QFile file(path(fileName));
		REQUIRE(file.open(QIODevice::ReadOnly));
		return file.readAll();
	}

	// As if the user chose it in the main window
	void chooseDisplayMode(WPOPTIONS mode)
	{
		auto* comboBox = window().findChild<QComboBox*>("_wpModeComboBox");
		const int index = comboBox->findData(int(mode));
		REQUIRE(index >= 0);
		comboBox->setCurrentIndex(index);
		emit comboBox->activated(index);
	}

	bool titleShowsFile(const QString& fileName) { return window().windowTitle().endsWith(fileName); }
};

} // namespace

static QByteArray bytesOf(int value)
{
	return QByteArray(reinterpret_cast<const char*>(&value), sizeof(value));
}

TEST_CASE_METHOD(ListFixture, "Image ids lead to their places in the list", "[list]")
{
	addImages({ "a", "b", "c", "d" });
	removeImages({ "b" });
	addImages({ "e" });
	CHECK(listedImages() == QStringList{ "a", "c", "d", "e" });
	for (size_t i = 0; i < changer().numImages(); ++i)
	{
		const qulonglong id = changer().image(i).id();
		CHECK(changer().indexByID(id) == i);
		CHECK(changer().idByIndex(i) == id);
	}
}

TEST_CASE_METHOD(ListFixture, "Changes to the list count as unsaved", "[list]")
{
	CHECK_FALSE(changer().isListModified());
	addImages({ "a", "b" });
	CHECK(changer().isListModified());
	CHECK(titleShowsUnsavedMark());

	saveListInWindow("one"); // The window adds the extension
	CHECK(titleShowsFile("one.wil"));
	CHECK_FALSE(titleShowsUnsavedMark());
	REQUIRE(QFile::exists(path("one.wil")));

	auto* rows = window().findChild<QTreeWidget*>("_imageList");

	SECTION("Not when nothing changes")
	{
		changer().removeImages({ 12345 });
		changer().setStretchMode(0, changer().image(0).stretchMode());
		rows->clearSelection();
		chooseDisplayMode(CENTERED);
		CHECK_FALSE(changer().isListModified());
		CHECK_FALSE(titleShowsUnsavedMark());
	}
	SECTION("The last images are removed")
	{
		removeImages({ "a", "b" });
		CHECK(changer().isListModified());
		CHECK(titleShowsUnsavedMark());

		REQUIRE(changer().loadList(path("one.wil")));
		CHECK(listedImages() == QStringList{ "a", "b" });
		CHECK_FALSE(changer().isListModified());
		CHECK_FALSE(titleShowsUnsavedMark());
	}
	SECTION("Another display mode is chosen")
	{
		rows->topLevelItem(0)->setSelected(true);
		chooseDisplayMode(CENTERED);
		CHECK(changer().isListModified());
		CHECK(titleShowsUnsavedMark());
	}
	SECTION("An image is dropped on the window")
	{
		addImages({ "c" }); // Creates the file
		removeImages({ "c" });
		saveListInWindow("two.wil");
		dropOnWindow(imagePath("c"));
		CHECK(listedImages() == QStringList{ "a", "b", "c" });
		CHECK(changer().isListModified());
		CHECK(titleShowsUnsavedMark());
	}
}

TEST_CASE("Files are supported by their extension if Qt can read the format unless it is for icons", "[list]")
{
	for (const QByteArray& format : QImageReader::supportedImageFormats())
	{
		CAPTURE(format.toStdString());
		const bool isForIcons = format == "ico" || format == "cur" || format == "icns";
		CHECK(WallpaperChanger::isSupportedImageFile("C:/Folder/image." + format) != isForIcons);
		CHECK(WallpaperChanger::isSupportedImageFile("C:/Folder/image." + format.toUpper()) != isForIcons);
	}
	for (const char* path : { "photo.jpg.txt", "folder.png/readme", "folder.png/notes.txt", "jpg", "image.", "" })
	{
		CAPTURE(path);
		CHECK_FALSE(WallpaperChanger::isSupportedImageFile(path));
	}
}

TEST_CASE_METHOD(ListFixture, "The dimensions are shown also if Qt only has them after decoding", "[list]")
{
	QImage image(8, 4, QImage::Format_RGB32);
	image.fill(Qt::darkCyan);
	REQUIRE(image.save(path("a.bmp")));
	// A negative height means that the rows are stored from top to bottom. QImageReader::size() is not valid then.
	static constexpr int HeightOffset = 22;
	writeFile("a.bmp", readFile("a.bmp").replace(HeightOffset, sizeof(int), bytesOf(-4)));

	REQUIRE(changer().addImage(path("a.bmp")));
	CHECK(window().findChild<QTreeWidget*>("_imageList")->topLevelItem(0)->text(DimensionsColumn) == "8x4");
}

TEST_CASE_METHOD(ListFixture, "The bits per pixel are shown with two decimals", "[list]")
{
	addImages({ "a" });
	const QString bpp = window().findChild<QTreeWidget*>("_imageList")->topLevelItem(0)->text(BppColumn);
	CAPTURE(bpp);
	CHECK(QRegularExpression{ R"(^\d+\.\d\d$)" }.match(bpp).hasMatch());
}

TEST_CASE_METHOD(ListFixture, "The format column shows the file extension also for a loaded list", "[list]")
{
	QImage image(8, 8, QImage::Format_RGB32);
	image.fill(Qt::darkCyan);
	REQUIRE(image.save(path("a.tif"), "PNG")); // The contents do not matter
	REQUIRE(changer().addImage(path("a.tif")));
	const auto shownFormat = [this] { return window().findChild<QTreeWidget*>("_imageList")->topLevelItem(0)->text(ImageFormatColumn); };
	CHECK(shownFormat() == "TIF");

	REQUIRE(changer().saveList(path("list.wil")));
	REQUIRE(changer().loadList(path("list.wil")));
	CHECK(shownFormat() == "TIF");
}

TEST_CASE_METHOD(ListFixture, "The chosen display mode is shown and saved and used for the wallpaper", "[list][displaymode]")
{
	addImages({ "a", "b" });
	const auto [mode, name] = GENERATE(table<WPOPTIONS, QString>({
		{ CENTERED, "Center" }, { FIT, "Fit" }, { FILL, "Fill" }, { STRETCHED, "Stretch" }, { TILED, "Tile" }
	}));
	CAPTURE(name);
	auto* rows = window().findChild<QTreeWidget*>("_imageList");
	const auto rowOf = [rows](const QString& image) { return rows->findItems(image + ".png", Qt::MatchExactly, FileNameColumn).value(0); };

	CHECK(rowOf("a")->text(DisplayModeColumn) == "Fit");
	rows->clearSelection();
	rowOf("a")->setSelected(true);
	chooseDisplayMode(mode);
	REQUIRE(changer().saveList(path("list.wil")));
	REQUIRE(changer().loadList(path("list.wil")));

	CHECK(rowOf("a")->text(DisplayModeColumn) == name);
	CHECK(rowOf("b")->text(DisplayModeColumn) == "Fit");
	const auto* comboBox = window().findChild<QComboBox*>("_wpModeComboBox");
	rows->setCurrentItem(rowOf("b"));
	CHECK(comboBox->currentText() == "Fit");
	rows->setCurrentItem(rowOf("a"));
	CHECK(comboBox->currentText() == name);

	changer().setWallpaper(indexOf("a"));
	CHECK(lastDisplayMode() == mode);
}

TEST_CASE_METHOD(ListFixture, "Choosing a display mode keeps the selection", "[list][displaymode]")
{
	addImages({ "a", "b", "c" });
	auto* rows = window().findChild<QTreeWidget*>("_imageList");
	const QList<QTreeWidgetItem*> selected{ rows->topLevelItem(0), rows->topLevelItem(2) };
	rows->setCurrentItem(selected.front());
	selected.back()->setSelected(true);
	const QTreeWidgetItem* notSelected = rows->topLevelItem(1);

	for (const auto& [mode, name] : { std::pair{ FILL, "Fill" }, std::pair{ TILED, "Tile" } })
	{
		chooseDisplayMode(mode);
		for (const QTreeWidgetItem* row : selected)
		{
			CHECK(row->isSelected());
			CHECK(row->text(DisplayModeColumn) == name);
		}
		CHECK(rows->currentItem() == selected.front());
		CHECK_FALSE(notSelected->isSelected());
		CHECK(notSelected->text(DisplayModeColumn) == "Fit");
	}
	CHECK(changer().image(0).stretchMode() == TILED);
	CHECK(changer().image(1).stretchMode() == FIT);
	CHECK(changer().image(2).stretchMode() == TILED);
}

TEST_CASE_METHOD(ListFixture, "Display modes in list files keep their numbers and unknown ones load as Fit", "[list][displaymode]")
{
	addImages({ "a" });
	REQUIRE(changer().saveList(path("list.wil")));
	// The mode is stored last
	const QByteArray withoutMode = readFile("list.wil").chopped(sizeof(int));

	// 2 was "Default" in old versions
	const auto [number, mode] = GENERATE(table<int, WPOPTIONS>({
		{ 0, CENTERED }, { 1, FIT }, { 2, FIT }, { 3, FILL }, { 4, STRETCHED }, { 5, TILED }, { 6, FIT }, { -1, FIT }
	}));
	CAPTURE(number);
	writeFile("list.wil", withoutMode + bytesOf(number));
	REQUIRE(changer().loadList(path("list.wil")));
	CHECK(changer().image(0).stretchMode() == mode);
	CHECK_FALSE(changer().isListModified());
}

TEST_CASE_METHOD(ListFixture, "A list file of version 1 is loaded and the next save converts it", "[list]")
{
	const auto recordStart = [this](const QString& name, int width, int height, int fileSize) {
		const QByteArray imageFile = imagePath(name).toUtf8();
		return bytesOf(int(imageFile.size())) + imageFile + bytesOf(width) + bytesOf(height) + bytesOf(fileSize);
	};
	const QByteArray first = recordStart("a", 1920, 1080, 300'000);
	const QByteArray second = recordStart("картинка", 640, 480, 50'000);
	const QByteArray unusedImageFormat = bytesOf(7);
	const QByteArray version1 = first + unusedImageFormat + bytesOf(TILED) + second + unusedImageFormat + bytesOf(2);
	const QByteArray version2 = "WIL2" + first + bytesOf(TILED) + second + bytesOf(FIT);

	const auto checkList = [this] {
		CHECK(listedImages() == QStringList{ "a", "картинка" });
		CHECK(changer().image(0).params() == ImgParams{ 1920, 1080, 300'000, TILED });
		CHECK(changer().image(1).params() == ImgParams{ 640, 480, 50'000, FIT }); // 2 was "Default" in old versions
	};

	writeFile("list.wil", version1);
	REQUIRE(changer().loadList(path("list.wil")));
	checkList();
	CHECK_FALSE(changer().isListModified());
	CHECK(readFile("list.wil") == version1);

	REQUIRE(changer().saveList(path("list.wil")));
	CHECK(readFile("list.wil") == version2);
	REQUIRE(changer().loadList(path("list.wil")));
	checkList();

	writeFile("short.wil", version1.chopped(1));
	REQUIRE(changer().loadList(path("short.wil")));
	CHECK(listedImages() == QStringList{ "a" });
	CHECK(changer().isListModified());
}

TEST_CASE_METHOD(ListFixture, "Cancelling Save As keeps the list's file and the unsaved mark", "[list]")
{
	addImages({ "a" });
	saveListInWindow("one.wil");
	addImages({ "b" });

	action("actionSave_Image_List_As")->trigger();
	CHECK(titleShowsFile("one.wil"));
	CHECK(titleShowsUnsavedMark());

	action("actionSave_Image_List")->trigger();
	CHECK_FALSE(changer().isListModified());
	REQUIRE(changer().loadList(path("one.wil")));
	CHECK(listedImages() == QStringList{ "a", "b" });
}

TEST_CASE_METHOD(ListFixture, "A list that cannot be saved stays unsaved", "[list]")
{
	addImages({ "a" });
	SECTION("A folder has the name of the file")
	{
		REQUIRE(QDir().mkdir(path("folder.wil")));
		CHECK_FALSE(changer().saveList(path("folder.wil")));
		CHECK(changer().isListModified());
	}
#ifdef Q_OS_WIN // Elsewhere an open file can be replaced
	SECTION("The file is open and cannot be replaced")
	{
		REQUIRE(changer().saveList(path("list.wil")));
		const QByteArray saved = readFile("list.wil");
		addImages({ "b" });

		QFile openFile(path("list.wil"));
		REQUIRE(openFile.open(QIODevice::ReadOnly));
		CHECK_FALSE(changer().saveList(path("list.wil")));
		CHECK(changer().isListModified());
		CHECK(openFile.readAll() == saved);
	}
#endif
}

TEST_CASE_METHOD(ListFixture, "Opening another list asks about unsaved changes", "[list]")
{
	addImages({ "a" });
	saveListInWindow("other.wil");
	addImages({ "b" });
	saveListInWindow("one.wil");

	SECTION("No question without unsaved changes")
	{
		dropOnWindow(path("other.wil"));
		CHECK(dialogs.takeNumMessageBoxes() == 0);
		CHECK(titleShowsFile("other.wil"));
	}
	SECTION("Cancel keeps the list")
	{
		addImages({ "c" });
		dialogs.answer({ QMessageBox::Cancel });
		dropOnWindow(path("other.wil"));
		CHECK(dialogs.takeNumMessageBoxes() == 1);
		CHECK(listedImages() == QStringList{ "a", "b", "c" });
		CHECK(titleShowsFile("one.wil"));
		CHECK(titleShowsUnsavedMark());
	}
	SECTION("Discard opens the other list")
	{
		addImages({ "c" });
		dialogs.answer({ QMessageBox::Discard });
		dropOnWindow(path("other.wil"));
		CHECK(dialogs.takeNumMessageBoxes() == 1);
		CHECK(listedImages() == QStringList{ "a" });
		CHECK(titleShowsFile("other.wil"));
		CHECK_FALSE(titleShowsUnsavedMark());
	}
	SECTION("Save saves the changes and then opens the other list")
	{
		addImages({ "c" });
		dialogs.answer({ QMessageBox::Save });
		dialogs.chooseFile(path("other.wil"));
		action("actionLoad_Image_List")->trigger();
		CHECK(dialogs.takeNumMessageBoxes() == 1);
		CHECK(listedImages() == QStringList{ "a" });
		CHECK(titleShowsFile("other.wil"));

		REQUIRE(changer().loadList(path("one.wil")));
		CHECK(listedImages() == QStringList{ "a", "b", "c" });
	}
}

TEST_CASE_METHOD(ListFixture, "A damaged list file is reported and does not replace the list", "[list]")
{
	addImages({ "a", "b" });
	saveListInWindow("good.wil");
	const QByteArray good = readFile("good.wil");

	const std::vector<std::pair<const char*, QByteArray>> damagedFiles{
		{ "A path length too large, at the start", bytesOf(0x7fffffff) + "garbage" },
		{ "A negative path length, after good entries", good + bytesOf(-5) + "garbage" },
		{ "Cut short in the first entry", good.left(12) },
		{ "An unknown format version", "WIL3" + good.sliced(4) },
	};
	for (const auto& [damage, contents] : damagedFiles)
	{
		INFO(damage);
		writeFile("damaged.wil", contents);
		dropOnWindow(path("damaged.wil"));
		CHECK(dialogs.takeNumMessageBoxes() == 1);
		CHECK(listedImages() == QStringList{ "a", "b" });
		CHECK(window().findChild<QTreeWidget*>("_imageList")->topLevelItemCount() == 2);
		CHECK_FALSE(changer().isListModified());
		CHECK(titleShowsFile("good.wil"));
	}
}

TEST_CASE_METHOD(ListFixture, "A list file cut short loads its complete entries and counts as unsaved", "[list]")
{
	addImages({ "a", "b", "c" });
	REQUIRE(changer().saveList(path("list.wil")));
	writeFile("short.wil", readFile("list.wil").chopped(10));

	CHECK(changer().loadList(path("short.wil")));
	CHECK(listedImages() == QStringList{ "a", "b" });
	CHECK(changer().isListModified());
}

TEST_CASE_METHOD(ListFixture, "The longest possible path is saved and loaded", "[list]")
{
	static constexpr int MaxWindowsPathLength = 32767;
	const QString longPath = "C:/" + QString(MaxWindowsPathLength - 3, u'字'); // 3 bytes in UTF-8
	// The file does not have to exist: images with parameters are not read
	REQUIRE(changer().addImage(longPath, ImgParams{ 8, 8, 100, FIT }));
	addImages({ "a" });
	REQUIRE(changer().saveList(path("list.wil")));

	REQUIRE(changer().loadList(path("list.wil")));
	REQUIRE(changer().numImages() == 2);
	CHECK((changer().image(0).imageFilePath() == longPath)); // The path is too long to be printed on a failure
	CHECK_FALSE(changer().isListModified());
}

TEST_CASE_METHOD(ListFixture, "An empty list is loaded from its file and from an empty file", "[list]")
{
	SECTION("A saved empty list")
	{
		REQUIRE(changer().saveList(path("empty.wil")));
	}
	SECTION("An empty file")
	{
		writeFile("empty.wil", {}); // How version 1 stores an empty list
	}
	addImages({ "a" });
	CHECK(changer().loadList(path("empty.wil")));
	CHECK(changer().numImages() == 0);
	CHECK_FALSE(changer().isListModified());
}

TEST_CASE_METHOD(ListFixture, "A list with a non-ASCII file name is opened again at the next start", "[list][restart]")
{
	const QString fileName = "список ▶.wil";
	addImages({ "a", "картинка" });
	REQUIRE(changer().saveList(path(fileName)));
	dropOnWindow(path(fileName));
	CHECK(QSettings().value(SETTINGS_IMAGE_LIST_FILE).toString() == path(fileName));

	restartApp();
	CHECK(listedImages() == QStringList{ "a", "картинка" });
	CHECK(titleShowsFile(fileName));
}
