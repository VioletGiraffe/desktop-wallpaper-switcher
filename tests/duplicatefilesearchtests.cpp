#include "appfixture.h"
#include "duplicatefilesearch.h"

DISABLE_COMPILER_WARNINGS
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QProgressBar>
#include <QThread>
#include <QTreeWidget>
RESTORE_COMPILER_WARNINGS

#ifdef Q_OS_WIN
#include <Windows.h>
#endif

#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace {

// addImages() creates files with the same contents for the names of one call, and for calls with the same image size
class DuplicateSearchFixture : public AppFixture
{
protected:
	DuplicateSearchFixture()
	{
		QObject::connect(&*search, &DuplicateFileSearch::finished, &*search, [this](const std::vector<qulonglong>& ids) {
			++numFinished;
			// Every reported image has to be in the list
			for (const qulonglong id : ids)
				extraCopies.push_back(QFileInfo(changer().image(changer().indexByID(id)).imageFilePath()).completeBaseName());
			extraCopies.sort();
		});
	}

	[[nodiscard]] bool waitUntilFinished()
	{
		return waitUntil([this] { return numFinished > 0; });
	}

	// Makes the file take a while to read. It stays a valid image.
	void enlargeFile(const QString& name)
	{
		REQUIRE(QFile::resize(imagePath(name), 100'000'000));
	}

	// Starts a search whose first file is still being read
	void startReadingLargeFile()
	{
		search->start();
		QThread::msleep(20); // Until the background thread has opened the file
	}

	std::optional<DuplicateFileSearch> search{ std::in_place, changer() };
	int numFinished = 0;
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
	// The selection from before the search must not add the copies that are to be kept
	rows->selectAll();

	action("actionFind_duplicate_files_on_disk")->trigger();
	CHECK_FALSE(progressBar->isHidden());
	REQUIRE(waitUntil([progressBar] { return progressBar->isHidden(); }));
	CHECK(selectedImages() == QStringList{ "b", "d", "e" });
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
		changer().removeImages({ changer().image(0).id() });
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
		QObject::connect(&*search, &DuplicateFileSearch::progress, &*search, [this](size_t numFilesRead, size_t) {
			if (numFilesRead == 2)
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
	addImages({ "large", "a", "b" });
	enlargeFile("large");
	REQUIRE(changer().saveList(path("list.wil")));

	startReadingLargeFile();
	REQUIRE(changer().loadList(path("list.wil")));
	CHECK(numFinished == 1);
	CHECK(extraCopies.isEmpty());

	// Nothing that the first search has left behind may affect the next one
	int numProgressReports = 0;
	QObject::connect(&*search, &DuplicateFileSearch::progress, &*search, [&numProgressReports] { ++numProgressReports; });
	search->start();
	REQUIRE(waitUntil([this] { return numFinished == 2; }));
	QCoreApplication::processEvents();
	CHECK(numFinished == 2);
	CHECK(numProgressReports == 4); // 0 to 3 files read
	CHECK(extraCopies == QStringList{ "b" });
}

TEST_CASE_METHOD(DuplicateSearchFixture, "A file is deleted while the search for duplicates reads it", "[duplicates][deletion]")
{
	addImages({ "large" });
	enlargeFile("large");
	addImages({ "a", "b" }, QSize(9, 9));

	startReadingLargeFile();
	CHECK(changer().deleteImagesFromDisk({ idOf("large") }, DeletionMode::Permanent).empty());
	CHECK_FALSE(QFile::exists(imagePath("large")));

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

	addImages({ "large" });
	enlargeFile("large");
	addImages({ "a", "b" }, QSize(9, 9));

	SECTION("When it is started during the deletion")
	{
		watcher.duringDeletion = [this] { search->start(); };
		CHECK(changer().deleteImagesFromDisk({ idOf("large") }, DeletionMode::Permanent).empty());
	}
	SECTION("When another deletion has ended during the deletion")
	{
		addImages({ "large2" });
		enlargeFile("large2");
		startReadingLargeFile();
		watcher.duringDeletion = [this] {
			CHECK(changer().deleteImagesFromDisk({ idOf("a") }, DeletionMode::Permanent).empty());
		};
		const std::vector<qulonglong> largeIds{ idOf("large"), idOf("large2") };
		CHECK(changer().deleteImagesFromDisk(largeIds, DeletionMode::Permanent).empty());
	}
	CHECK_FALSE(listedImages().contains("large"));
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
	addImages({ "large", "a" });
	enlargeFile("large");
	startReadingLargeFile();
	search.reset();
	QCoreApplication::processEvents();
	CHECK(numFinished == 0);
}
