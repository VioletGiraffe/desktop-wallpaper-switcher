#pragma once

#include "wallpaperchanger.h"
#include "compiler/compiler_warnings_control.h"
#include "threading/cinterruptablethread.h"

DISABLE_COMPILER_WARNINGS
#include <QObject>
RESTORE_COMPILER_WARNINGS

#include <atomic>
#include <filesystem>
#include <map>
#include <vector>

// Searches the wallpaper list for different files with the same contents, reading them on a background thread
class DuplicateFileSearch : public QObject, private WallpaperWatcher
{
	Q_OBJECT

public:
	// wpChanger must outlive this object
	explicit DuplicateFileSearch(WallpaperChanger& wpChanger, QObject* parent = nullptr);
	// Waits for the file that is being read
	~DuplicateFileSearch() override;

	// Does nothing while a search is running
	void start();

signals:
	void progress(size_t numFilesRead, size_t numFiles);
	// extraCopies: for each set of files with the same contents, the images of all files except the first one.
	// Empty if the search ended early because another list was loaded.
	void finished(const std::vector<qulonglong /*ids*/>& extraCopies);

private:
	void listCleared() override;
	void aboutToDeleteFiles() override;
	void finishedDeletingFiles() override;

	void startReading();
	// Runs on the background thread. Continues from _nextImage.
	void readFiles(const std::atomic<bool>& cancellationRequested);
	void onAllFilesRead();
	// Requires that the thread has been joined
	void finish(const std::vector<qulonglong>& extraCopies);

private:
	struct ImageFile {
		std::filesystem::path path;
		std::vector<qulonglong> imageIds; // Several if the list has the same file more than once
	};

	WallpaperChanger& _wpChanger;
	bool _running = false;
	bool _deletingFiles = false;
	bool _continueAfterDeletion = false;
	// Tells the queued calls of the current search from those of one that ended early. The background thread reads it: must only change
	// when the thread has been joined.
	int _searchNumber = 0;

	// The background thread uses these while it runs: the other functions may access them only when it has been joined
	std::vector<Image> _images;
	size_t _nextImage = 0;
	std::map<qulonglong /*contents hash*/, std::vector<ImageFile>> _filesByContents;

	// Last: destroyed first, which joins the thread before the members it uses are gone
	CInterruptableThread _thread{ "Duplicate search" };
};
