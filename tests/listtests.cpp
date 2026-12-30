#include "appfixture.h"
#include "settings.h"

DISABLE_COMPILER_WARNINGS
#include <QByteArray>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonValue>
#include <QLabel>
#include <QRegularExpression>
#include <QSettings>
#include <QStatusBar>
#include <QTreeWidget>
RESTORE_COMPILER_WARNINGS

#include <array>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace {

// The first line of a list file
const QByteArray Header = R"({"format":"image list","version":2})" "\n";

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

	QStringList pathsInFile(const QString& fileName)
	{
		QStringList paths;
		for (const QByteArray& line : readFile(fileName).split('\n'))
			if (const QJsonValue imagePath = QJsonDocument::fromJson(line)["path"]; imagePath.isString())
				paths.push_back(imagePath.toString());
		return paths;
	}

	QStringList loadedPaths()
	{
		QStringList paths;
		for (const auto& [id, image] : changer().images())
			paths.push_back(image.imageFilePath());
		return paths;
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

	// The size of the image comes before its file size
	QByteArray version1Entry(const QString& name, const std::array<int, 3>& sizes, int displayMode)
	{
		static constexpr int UnusedImageFormat = 7;
		const QByteArray imageFile = imagePath(name).toUtf8();
		return bytesOf(int(imageFile.size())) + imageFile + bytesOf(sizes[0]) + bytesOf(sizes[1]) + bytesOf(sizes[2]) + bytesOf(UnusedImageFormat) + bytesOf(displayMode);
	}

	static QByteArray bytesOf(int value) { return QByteArray(reinterpret_cast<const char*>(&value), sizeof(value)); }

	bool titleShowsFile(const QString& fileName) { return window().windowTitle().endsWith(fileName); }
};

} // namespace

TEST_CASE_METHOD(ListFixture, "Images keep their ids when others are added and removed and no id comes back", "[list]")
{
	addImages({ "a", "b", "c", "d" });
	const ImageId a = idOf("a"), b = idOf("b"), d = idOf("d");
	const Image* imageD = &changer().image(d);

	removeImages({ "b", "c" });
	addImages({ "e", "b" });
	CHECK(listedImages() == QStringList{ "a", "d", "e", "b" });
	CHECK(changer().image(a).imageFilePath() == imagePath("a"));
	CHECK(changer().image(d).imageFilePath() == imagePath("d"));
	CHECK(&changer().image(d) == imageD);
	CHECK_FALSE(changer().containsImage(b)); // Added again, with another id

	std::set<ImageId> ids;
	for (const auto& [id, image] : changer().images())
	{
		ids.insert(id);
		CHECK(&changer().image(id) == &image);
	}
	CHECK(ids.size() == 4);

	REQUIRE(changer().saveList(path("list.wil")));
	REQUIRE(changer().loadList(path("list.wil")));
	CHECK(listedImages() == QStringList{ "a", "d", "e", "b" });
	for (const ImageId id : ids)
		CHECK_FALSE(changer().containsImage(id));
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
		changer().removeImages({ ImageId{ 12345 } });
		changer().setStretchMode(idAt(0), imageAt(0).stretchMode());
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
		CAPTURE(format);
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
	if (displayModeOnThisSystem(mode) != mode)
		return; // Cannot be chosen, see the next test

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

	changer().setWallpaper(idOf("a"));
	CHECK(lastDisplayMode() == mode);
}

TEST_CASE_METHOD(ListFixture, "Tile is shown as Center on macOS and stays Tile in the list", "[list][displaymode]")
{
#ifdef Q_OS_MACOS
	const QString shownName = "Center";
#else
	const QString shownName = "Tile";
#endif
	addImages({ "a" }); // Creates the file
	writeFile("list.wil", Header + R"({"path":")" + imagePath("a").toUtf8() + R"(","mode":"tile"})");
	REQUIRE(changer().loadList(path("list.wil")));

	auto* rows = window().findChild<QTreeWidget*>("_imageList");
	rows->setCurrentItem(rows->topLevelItem(0));
	CHECK(rows->topLevelItem(0)->text(DisplayModeColumn) == shownName);
	const auto* comboBox = window().findChild<QComboBox*>("_wpModeComboBox");
	CHECK(comboBox->currentText() == shownName);
	CHECK((comboBox->findText("Tile") >= 0) == (shownName == "Tile"));

	REQUIRE(changer().saveList(path("list.wil")));
	CHECK(readFile("list.wil").contains(R"("mode":"tile")"));
}

TEST_CASE_METHOD(ListFixture, "Choosing a display mode keeps the selection", "[list][displaymode]")
{
	addImages({ "a", "b", "c" });
	auto* rows = window().findChild<QTreeWidget*>("_imageList");
	const QList<QTreeWidgetItem*> selected{ rows->topLevelItem(0), rows->topLevelItem(2) };
	rows->setCurrentItem(selected.front());
	selected.back()->setSelected(true);
	const QTreeWidgetItem* notSelected = rows->topLevelItem(1);

	for (const auto& [mode, name] : { std::pair{ FILL, "Fill" }, std::pair{ STRETCHED, "Stretch" } })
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
	CHECK(imageAt(0).stretchMode() == STRETCHED);
	CHECK(imageAt(1).stretchMode() == FIT);
	CHECK(imageAt(2).stretchMode() == STRETCHED);
}

TEST_CASE_METHOD(ListFixture, "Display modes in list files of version 1 keep their numbers and unknown ones load as Fit", "[list][displaymode]")
{
	// 2 was "Default" in old versions
	const auto [number, mode] = GENERATE(table<int, WPOPTIONS>({
		{ 0, CENTERED }, { 1, FIT }, { 2, FIT }, { 3, FILL }, { 4, STRETCHED }, { 5, TILED }, { 6, FIT }, { -1, FIT }
	}));
	CAPTURE(number);
	writeFile("list.wil", version1Entry("a", { 8, 8, 100 }, number));
	REQUIRE(changer().loadList(path("list.wil")));
	CHECK(imageAt(0).stretchMode() == mode);
	CHECK_FALSE(changer().isListModified());
}

TEST_CASE_METHOD(ListFixture, "A list file of version 1 is loaded and the next save converts it", "[list]")
{
	const QByteArray version1 = version1Entry("a", { 1920, 1080, 300'000 }, TILED) + version1Entry("картинка", { 640, 480, 50'000 }, FIT);
	const QByteArray version2 = Header
		+ R"({"fileSize":300000,"height":1080,"mode":"tile","path":"a.png","width":1920})" + '\n'
		+ R"({"fileSize":50000,"height":480,"mode":"fit","path":"картинка.png","width":640})" + '\n';

	const auto checkList = [this] {
		CHECK(listedImages() == QStringList{ "a", "картинка" });
		CHECK(imageAt(0).params() == ImgParams{ 1920, 1080, 300'000, TILED });
		CHECK(imageAt(1).params() == ImgParams{ 640, 480, 50'000, FIT });
		CHECK_FALSE(changer().isListModified());
	};

	writeFile("list.wil", version1);
	CHECK(changer().loadList(path("list.wil")) == 0);
	checkList();
	CHECK(readFile("list.wil") == version1);

	REQUIRE(changer().saveList(path("list.wil")));
	CHECK(readFile("list.wil") == version2);
	CHECK(changer().loadList(path("list.wil")) == 0);
	checkList();

	writeFile("short.wil", version1.chopped(1));
	CHECK(changer().loadList(path("short.wil")) == 1);
	CHECK(listedImages() == QStringList{ "a" });
	CHECK(changer().isListModified());
}

TEST_CASE_METHOD(ListFixture, "A list file of version 1 that starts with a brace is recognized", "[list]")
{
	// The path's length is the first byte
	const QByteArray imageFile = "C:/" + QByteArray('{' - 3, 'a');
	writeFile("list.wil", bytesOf('{') + imageFile + bytesOf(8) + bytesOf(8) + bytesOf(100) + bytesOf(7) + bytesOf(FIT));
	REQUIRE(readFile("list.wil").startsWith('{'));
	CHECK(changer().loadList(path("list.wil")) == 0);
	REQUIRE(changer().numImages() == 1);
	CHECK(imageAt(0).imageFilePath() == QString(imageFile));
}

TEST_CASE_METHOD(ListFixture, "A list can be moved together with the images in its folder and below", "[list]")
{
	for (const char* folder : { "lists/below", "lists 2" })
		REQUIRE(QDir().mkpath(path(folder)));
	addImages({ "lists/a", "lists/below/b", "c", "lists 2/d" });
	REQUIRE(changer().saveList(path("lists/list.wil")));

	CHECK(pathsInFile("lists/list.wil") == QStringList{ "a.png", "below/b.png", imagePath("c"), imagePath("lists 2/d") });

	REQUIRE(QDir().rename(path("lists"), path("moved")));
	REQUIRE(changer().loadList(path("moved/list.wil")));
	CHECK(loadedPaths() == QStringList{ imagePath("moved/a"), imagePath("moved/below/b"), imagePath("c"), imagePath("lists 2/d") });
	CHECK_FALSE(changer().isListModified());

	// Saved in another folder
	REQUIRE(changer().saveList(path("list.wil")));
	CHECK(pathsInFile("list.wil") == QStringList{ "moved/a.png", "moved/below/b.png", "c.png", "lists 2/d.png" });

	// Written by hand
	writeFile("moved/list.wil", Header + R"({"path":"../c.png"})");
	REQUIRE(changer().loadList(path("moved/list.wil")));
	CHECK(loadedPaths() == QStringList{ imagePath("c") });
}

TEST_CASE_METHOD(ListFixture, "Absolute paths from Windows and macOS stay the same in a list that is opened on either", "[list]")
{
	const QStringList paths{ "C:/Pictures/a.jpg", "/Users/me/b.jpg" };
	QByteArray contents = Header;
	for (const QString& imagePath : paths)
		contents += R"({"path":")" + imagePath.toUtf8() + R"("})" "\n";
	writeFile("list.wil", contents);
	REQUIRE(changer().loadList(path("list.wil")) == 0);
	CHECK(loadedPaths() == paths);

	REQUIRE(QDir().mkpath(path("other")));
	REQUIRE(changer().saveList(path("other/list.wil")));
	CHECK(pathsInFile("other/list.wil") == paths);
}

#ifdef Q_OS_WIN // Elsewhere these are different folders
TEST_CASE_METHOD(ListFixture, "The current wallpaper is kept if the path of the list has another letter case", "[list][restart]")
{
	addImages({ "a", "b", "c" });
	REQUIRE(changer().setWallpaper(idOf("b")));
	const QString listPath = path("list.wil").toUpper();
	REQUIRE(listPath != path("list.wil"));
	REQUIRE(changer().saveList(listPath));
	CHECK(readFile("list.wil").contains(R"("path":"b.png")"));
	QSettings().setValue(SETTINGS_IMAGE_LIST_FILE, listPath);

	restartApp();
	CHECK(currentImage() == "b");
	CHECK(switchToNext(1) == QStringList{ "c" });
}
#endif

TEST_CASE_METHOD(ListFixture, "Every display mode is stored by its name", "[list][displaymode]")
{
	const auto [mode, name] = GENERATE(table<WPOPTIONS, const char*>({
		{ CENTERED, "center" }, { FIT, "fit" }, { FILL, "fill" }, { STRETCHED, "stretch" }, { TILED, "tile" }
	}));
	CAPTURE(name);
	addImages({ "a" });
	changer().setStretchMode(idAt(0), mode);
	REQUIRE(changer().saveList(path("list.wil")));
	CHECK(readFile("list.wil").contains(QByteArray(R"("mode":")") + name + '"'));
	REQUIRE(changer().loadList(path("list.wil")));
	CHECK(imageAt(0).stretchMode() == mode);
}

TEST_CASE_METHOD(ListFixture, "A list file edited by hand or by a later version of the app is loaded", "[list]")
{
	addImages({ "a" }); // Creates the file
	const ImgParams paramsOfFile = imageAt(0).params();
	const QByteArray a = imagePath("a").toUtf8();

	const std::vector<std::tuple<const char*, QByteArray, ImgParams>> files{
		{ "Unknown fields", R"({"format":"image list","later":1,"version":2})" "\n" R"({"later":{"x":[1]},"path":")" + a + R"(","width":10,"height":20,"fileSize":30,"mode":"tile"})", ImgParams{ 10, 20, 30, TILED } },
		{ "An unknown mode", Header + R"({"path":")" + a + R"(","width":10,"height":20,"fileSize":30,"mode":"later"})", ImgParams{ 10, 20, 30, FIT } },
		{ "Only the path", Header + R"({"path":")" + a + R"("})", paramsOfFile },
		{ "No size", Header + R"({"mode":"fill","path":")" + a + R"(","width":10})", ImgParams{ paramsOfFile._width, paramsOfFile._height, paramsOfFile._fileSize, FILL } },
		{ "Windows line ends, a byte order mark and empty lines", "\xEF\xBB\xBF" + Header.chopped(1) + "\r\n\r\n" R"({"path":")" + a + R"("})" "\r\n \r\n", paramsOfFile },
	};
	for (const auto& [difference, contents, params] : files)
	{
		INFO(difference);
		writeFile("list.wil", contents);
		CHECK(changer().loadList(path("list.wil")) == 0);
		CHECK(listedImages() == QStringList{ "a" });
		CHECK(imageAt(0).params() == params);
		CHECK_FALSE(changer().isListModified());
	}

	// No sizes, and no image file to read them from
	writeFile("list.wil", Header + R"({"path":")" + imagePath("missing").toUtf8() + R"("})");
	CHECK(changer().loadList(path("list.wil")) == 0);
	CHECK(listedImages() == QStringList{ "missing" });
	CHECK(window().findChild<QTreeWidget*>("_imageList")->topLevelItem(0)->text(BppColumn).isEmpty());
}

TEST_CASE_METHOD(ListFixture, "Damaged entries of a list file are skipped and reported", "[list][restart]")
{
	addImages({ "a", "b", "c" });
	REQUIRE(changer().saveList(path("list.wil")));
	QList<QByteArray> lines = readFile("list.wil").split('\n');
	REQUIRE(lines.size() == 5); // The header, the images, and nothing after the last line end
	lines[2].chop(3);
	lines.insert(3, R"({"path":""})");
	lines.insert(4, "[]");
	writeFile("damaged.wil", lines.join('\n'));

	dropOnWindow(path("damaged.wil"));
	CHECK(dialogs.takeNumMessageBoxes() == 1);
	CHECK(listedImages() == QStringList{ "a", "c" });
	CHECK(titleShowsFile("damaged.wil"));
	CHECK(titleShowsUnsavedMark());

	restartApp();
	CHECK(dialogs.takeNumMessageBoxes() == 0); // The window is not open yet
	CHECK(listedImages() == QStringList{ "a", "c" });
	const auto statusTexts = [this] {
		QStringList texts;
		for (const QLabel* label : window().statusBar()->findChildren<QLabel*>())
			texts.push_back(label->text());
		return texts.join('|');
	};
	CHECK(statusTexts().contains("skipped in the image list: 3"));

	writeFile("damaged.wil", "garbage");
	restartApp();
	CHECK(changer().numImages() == 0);
	CHECK(statusTexts().contains("Failed to load the image list"));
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
		{ "Not a list", "garbage" },
		{ "Shorter than the shortest list", "{" },
		{ "Another kind of JSON file", R"({"version":2})" "\n" + good },
		{ "All entries are damaged", Header + "garbage\ngarbage\n" },
		{ "A later version", QByteArray(good).replace(R"("version":2)", R"("version":3)") },
		{ "Version 1 with a path length too large", bytesOf(32767 * 3 + 1) + "garbage" },
		{ "Version 1 with a damaged path length after a good entry", version1Entry("a", { 8, 8, 100 }, FIT) + bytesOf(-5) + "garbage" },
		{ "Version 1 cut short in the first entry", version1Entry("a", { 8, 8, 100 }, FIT).left(12) },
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

	CHECK(changer().loadList(path("short.wil")) == 1);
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
	CHECK((imageAt(0).imageFilePath() == longPath)); // The path is too long to be printed on a failure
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
