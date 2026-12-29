#include "appfixture.h"
#include "duplicatefilesearch.h"

DISABLE_COMPILER_WARNINGS
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QProgressBar>
#include <QStatusBar>
#include <QThread>
#include <QTreeWidget>
RESTORE_COMPILER_WARNINGS

#ifdef Q_OS_WIN
#include <Windows.h>
#endif

#include <filesystem>
#include <functional>
#include <optional>
#include <system_error>
#include <utility>
#include <vector>

namespace {

// addImages() creates files with the same contents for the names of one call, and for calls with the same image size
class DuplicateSearchFixture : public AppFixture
{
protected:
	DuplicateSearchFixture()
	{
		QObject::connect(&*search, &DuplicateFileSearch::finished, &*search, [this](const std::vector<ImageId>& ids) {
			++numFinished;
			// Every reported image has to be in the list
			for (const ImageId id : ids)
				extraCopies.push_back(QFileInfo(changer().image(id).imageFilePath()).completeBaseName());
			extraCopies.sort();
		});
		QObject::connect(&*search, &DuplicateFileSearch::cancelled, &*search, [this] { ++numCancelled; });
	}

	[[nodiscard]] bool waitUntilFinished()
	{
		return waitUntil([this] { return numFinished > 0; });
	}

	// Two files with the same contents that take a while to compare. They stay valid images.
	void addLargeCopies()
	{
		addImages({ "large1", "large2" });
		for (const char* name : { "large1", "large2" })
			REQUIRE(QFile::resize(imagePath(name), LargeFileSize));
	}

	// Starts a search that is still comparing the large files. No other files may have the same size.
	void startComparingLargeFiles()
	{
		search->start();
		QThread::msleep(20); // Until the background thread has opened the files
	}

	static constexpr qint64 LargeFileSize = 300'000'000;

	std::optional<DuplicateFileSearch> search{ std::in_place, changer() };
	int numFinished = 0;
	int numCancelled = 0;
	QStringList extraCopies;
};

} // namespace

TEST_CASE_METHOD(AppFixture, "Finding duplicate files selects all copies but the first one", "[duplicates]")
{
	addImages({ "a", "b" });
	addImages({ "single" }, QSize(9, 9));
	addImages({ "c", "d" }, QSize(10, 10));
	addImages({ "e" });

	auto* rows = window().findChild<QTreeWidget*>("_imageList");
	const auto* progressBar = window().findChild<QProgressBar*>();
	REQUIRE(progressBar);
	const auto selectedImages = [rows] {
		QStringList names;
		for (const QTreeWidgetItem* row : rows->selectedItems())
			names.push_back(QFileInfo(row->text(FileNameColumn)).completeBaseName());
		names.sort();
		return names;
	};
	const auto statusText = [this] { return window().findChild<QStatusBar*>()->findChild<QLabel*>()->text(); };
	// The selection from before the search must not add the copies that are to be kept
	rows->selectAll();

	action("actionFind_duplicate_files_on_disk")->trigger();
	REQUIRE(waitUntil([&] { return statusText() == "Duplicate images found and selected: 3"; }));
	CHECK(progressBar->isHidden());
	CHECK(selectedImages() == QStringList{ "b", "d", "e" });

	removeImages(selectedImages());
	action("actionFind_duplicate_files_on_disk")->trigger();
	CHECK(waitUntil([&] { return statusText() == "No duplicate images found"; }));
	CHECK(progressBar->isHidden());
}

TEST_CASE_METHOD(AppFixture, "The progress of a search for duplicates is hidden when another list is loaded", "[duplicates]")
{
	addImages({ "a", "b" });
	REQUIRE(changer().saveList(path("list.wil")));
	const auto* progressBar = window().findChild<QProgressBar*>();
	REQUIRE(progressBar);

	action("actionFind_duplicate_files_on_disk")->trigger();
	QMetaObject::invokeMethod(&window(), "showDuplicateSearchProgress", Q_ARG(size_t, 1), Q_ARG(size_t, 2));
	REQUIRE_FALSE(progressBar->isHidden());
	REQUIRE(changer().loadList(path("list.wil")));
	CHECK(progressBar->isHidden());
}

TEST_CASE_METHOD(DuplicateSearchFixture, "Only files of the same size are compared", "[duplicates]")
{
	addImages({ "a", "b", "resized since it was added" });
	REQUIRE(QFile::resize(imagePath("resized since it was added"), 5000));

	size_t numCompared = 0;
	QObject::connect(&*search, &DuplicateFileSearch::progress, &*search, [&numCompared](size_t, size_t numFiles) { numCompared = numFiles; });
	search->start();
	REQUIRE(waitUntilFinished());
	CHECK(numCompared == 2);
	CHECK(extraCopies == QStringList{ "b" });
}

TEST_CASE_METHOD(DuplicateSearchFixture, "Symbolic links are compared by the files they lead to", "[duplicates]")
{
	addImages({ "target1", "copy of target1" });
	addImages({ "target2" }, QSize(9, 9));
	std::error_code error;
	for (const char* number : { "1", "2" })
	{
		const auto filePath = [&](const QString& name) { return QFileInfo(imagePath(name + number)).filesystemFilePath(); };
		std::filesystem::create_symlink(filePath("target"), filePath("link"), error);
		if (error)
		{
			WARN("Not tested: cannot create symbolic links: " << error.message());
			return;
		}
	}
	removeImages({ "target1", "copy of target1", "target2" });
	addImages({ "link1", "link2", "copy of target1" });

	search->start();
	REQUIRE(waitUntilFinished());
	CHECK(extraCopies == QStringList{ "copy of target1" });
}

TEST_CASE_METHOD(DuplicateSearchFixture, "Files of the same size are compared to their last byte", "[duplicates]")
{
	// Several of the blocks in which the files are read, the last one incomplete
	static constexpr qint64 Size = 2'500'000;
	addImages({ "a", "same as a", "b", "same as b", "c" });
	for (const char* name : { "a", "same as a", "b", "same as b", "c" })
		REQUIRE(QFile::resize(imagePath(name), Size));
	const auto writeByte = [this](const QString& name, qint64 position) {
		QFile file(imagePath(name));
		REQUIRE(file.open(QIODevice::ReadWrite));
		REQUIRE(file.seek(position));
		REQUIRE(file.write("x") == 1);
	};
	writeByte("b", Size - 1);
	writeByte("same as b", Size - 1);
	writeByte("c", 1'500'000);

	search->start();
	REQUIRE(waitUntilFinished());
	CHECK(extraCopies == QStringList{ "same as a", "same as b" });
}

TEST_CASE_METHOD(DuplicateSearchFixture, "A search for duplicates in an empty list finishes", "[duplicates]")
{
	search->start();
	CHECK(waitUntilFinished());
	CHECK(extraCopies.isEmpty());
}

TEST_CASE_METHOD(DuplicateSearchFixture, "A file listed twice is not a duplicate of itself", "[duplicates]")
{
	addImages({ "a", "a" });
	REQUIRE(changer().addImage(path("./a.png")));
#ifdef Q_OS_WIN
	REQUIRE(changer().addImage(path("A.PNG")));
#endif
	search->start();
	REQUIRE(waitUntilFinished());
	CHECK(extraCopies.isEmpty());
}

TEST_CASE_METHOD(DuplicateSearchFixture, "All entries of an extra copy are reported", "[duplicates]")
{
	SECTION("The file listed twice is an extra copy")
	{
		addImages({ "a", "b", "b" });
		search->start();
		REQUIRE(waitUntilFinished());
		CHECK(extraCopies == QStringList{ "b", "b" });
	}
	SECTION("The file listed twice is the first copy, and one of its entries leaves the list")
	{
		addImages({ "a", "a", "b" });
		search->start();
		changer().removeImages({ idAt(0) });
		REQUIRE(waitUntilFinished());
		CHECK(extraCopies == QStringList{ "b" });
	}
}

#ifdef Q_OS_WIN // Elsewhere any program can read an open file
TEST_CASE_METHOD(DuplicateSearchFixture, "Files that cannot be read are not duplicates of each other", "[duplicates]")
{
	addImages({ "a", "b" });
	std::vector<HANDLE> exclusivelyOpenFiles;
	for (const char* name : { "a", "b" })
	{
		exclusivelyOpenFiles.push_back(CreateFileW(imagePath(name).toStdWString().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
		CHECK(exclusivelyOpenFiles.back() != INVALID_HANDLE_VALUE);
	}
	search->start();
	CHECK(waitUntilFinished());
	CHECK(extraCopies.isEmpty());

	for (const HANDLE file : exclusivelyOpenFiles)
		CloseHandle(file);
}
#endif

TEST_CASE_METHOD(DuplicateSearchFixture, "Missing files are not duplicates of each other", "[duplicates]")
{
	addImages({ "a", "b", "c", "d" });
	REQUIRE(QFile::remove(imagePath("a")));
	REQUIRE(QFile::remove(imagePath("b")));
	search->start();
	REQUIRE(waitUntilFinished());
	CHECK(extraCopies == QStringList{ "d" });
}

TEST_CASE_METHOD(DuplicateSearchFixture, "Starting a running search again changes nothing", "[duplicates]")
{
	addImages({ "a", "b" });
	search->start();
	search->start();
	REQUIRE(waitUntilFinished());
	QCoreApplication::processEvents();
	CHECK(numFinished == 1);
	CHECK(extraCopies == QStringList{ "b" });

	search->start();
	CHECK(waitUntil([this] { return numFinished == 2; }));
}

TEST_CASE_METHOD(DuplicateSearchFixture, "Images can leave the list while it is searched for duplicates", "[duplicates]")
{
	addImages({ "a", "b", "c" });
	SECTION("After their files were read")
	{
		QObject::connect(&*search, &DuplicateFileSearch::progress, &*search, [this](size_t numFilesCompared, size_t) {
			if (numFilesCompared == 2)
				removeImages({ "a", "b" });
		});
		search->start();
		REQUIRE(waitUntilFinished());
		// The only copy left
		CHECK(extraCopies.isEmpty());
	}
	SECTION("Before their files were read")
	{
		search->start();
		removeImages({ "b" });
		REQUIRE(waitUntilFinished());
		CHECK(extraCopies == QStringList{ "c" });
	}
}

TEST_CASE_METHOD(DuplicateSearchFixture, "Loading another list ends the search for duplicates", "[duplicates]")
{
	addLargeCopies();
	addImages({ "a", "b" }, QSize(9, 9));
	REQUIRE(changer().saveList(path("list.wil")));

	startComparingLargeFiles();
	REQUIRE(changer().loadList(path("list.wil")));
	CHECK(numCancelled == 1);
	CHECK(numFinished == 0);

	// Nothing that the first search has left behind may affect the next one
	int numProgressReports = 0;
	QObject::connect(&*search, &DuplicateFileSearch::progress, &*search, [&numProgressReports] { ++numProgressReports; });
	search->start();
	REQUIRE(waitUntilFinished());
	QCoreApplication::processEvents();
	CHECK(numFinished == 1);
	CHECK(numProgressReports == 5); // 0 to 4 files compared
	CHECK(extraCopies == QStringList{ "b", "large2" });
}

TEST_CASE_METHOD(DuplicateSearchFixture, "A file is deleted while the search for duplicates reads it", "[duplicates][deletion]")
{
	addLargeCopies();
	addImages({ "a", "b" }, QSize(9, 9));

	startComparingLargeFiles();
	CHECK(changer().deleteImagesFromDisk({ idOf("large1") }, DeletionMode::Permanent).empty());
	CHECK_FALSE(QFile::exists(imagePath("large1")));

	REQUIRE(waitUntilFinished());
	CHECK(extraCopies == QStringList{ "b" });
}

TEST_CASE_METHOD(DuplicateSearchFixture, "The search for duplicates opens no file during a deletion", "[duplicates][deletion]")
{
	struct DeletionWatcher : WallpaperWatcher {
		std::function<void()> duringDeletion;
		void aboutToDeleteFiles() override
		{
			if (duringDeletion)
			{
				std::exchange(duringDeletion, nullptr)();
				QThread::msleep(20); // For the background thread to open a file, if it has been started
			}
		}
	} watcher;
	changer().addSubscriber(&watcher);

	addLargeCopies();
	addImages({ "a", "b" }, QSize(9, 9));
	const std::vector<ImageId> largeIds{ idOf("large1"), idOf("large2") };

	SECTION("When it is started during the deletion")
	{
		watcher.duringDeletion = [this] { search->start(); };
		CHECK(changer().deleteImagesFromDisk(largeIds, DeletionMode::Permanent).empty());
	}
	SECTION("When another deletion has ended during the deletion")
	{
		startComparingLargeFiles();
		watcher.duringDeletion = [this] {
			CHECK(changer().deleteImagesFromDisk({ idOf("a") }, DeletionMode::Permanent).empty());
		};
		CHECK(changer().deleteImagesFromDisk(largeIds, DeletionMode::Permanent).empty());
	}
	CHECK_FALSE(listedImages().contains("large1"));
	CHECK_FALSE(listedImages().contains("large2"));
	CHECK(waitUntilFinished());
	changer().removeSubscriber(&watcher);
}

TEST_CASE_METHOD(DuplicateSearchFixture, "Results are only reported after a deletion", "[duplicates][deletion]")
{
	struct DeletionWatcher : WallpaperWatcher {
		std::function<void()> duringDeletion;
		void aboutToDeleteFiles() override { duringDeletion(); }
	} watcher;
	changer().addSubscriber(&watcher);

	addImages({ "a", "b" });
	search->start();
	// Until the results are on their way
	QThread::msleep(100);
	watcher.duringDeletion = [this] {
		QCoreApplication::processEvents();
		CHECK(numFinished == 0);
	};
	CHECK(changer().deleteImagesFromDisk({ idOf("a") }, DeletionMode::Permanent).empty());
	REQUIRE(waitUntilFinished());
	CHECK(numFinished == 1);
	CHECK(extraCopies.isEmpty());
	changer().removeSubscriber(&watcher);
}

TEST_CASE_METHOD(DuplicateSearchFixture, "Destroying a running search for duplicates is safe", "[duplicates]")
{
	addLargeCopies();
	startComparingLargeFiles();
	search.reset();
	QCoreApplication::processEvents();
	CHECK(numFinished == 0);
}
