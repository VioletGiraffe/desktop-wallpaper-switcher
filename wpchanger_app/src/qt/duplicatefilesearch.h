#pragma once

#include "wallpaperchanger.h"
#include "compiler/compiler_warnings_control.h"
#include "threading/cinterruptablethread.h"

DISABLE_COMPILER_WARNINGS
#include <QObject>
RESTORE_COMPILER_WARNINGS

#include <vector>

// Searches the wallpaper list for different files with the same contents, on a background thread.
// Only reads files of the same size, and stops at their first difference.
class DuplicateFileSearch : public QObject, private WallpaperWatcher
{
	Q_OBJECT

public:
	// wpChanger must outlive this object
	explicit DuplicateFileSearch(WallpaperChanger& wpChanger, QObject* parent = nullptr);
	// Waits for the block that is being read
	~DuplicateFileSearch() override;

	// Does nothing while a search is running
	void start();

signals:
	// Only counts the files that have to be compared. Not emitted if there are none.
	void progress(size_t numFilesCompared, size_t numFiles);
	// extraCopies: for each set of files with the same contents, the images of all files except the first one
	void finished(const std::vector<ImageId>& extraCopies);
	// The search ended early because another list was loaded
	void cancelled();

private:
	// For files with the same contents: the images of each file. Several if the list has the file more than once.
	using ImagesByFile = std::vector<std::vector<ImageId>>;

	void listCleared() override;
	void aboutToDeleteFiles() override;
	void finishedDeletingFiles() override;

	void startThread();
	// Afterwards the thread has no file open, and nothing it has reported arrives any more
	void stopThread();
	void onAllFilesCompared(std::vector<ImagesByFile> filesWithCopies);

private:
	WallpaperChanger& _wpChanger;
	bool _running = false; // Also while the thread is stopped for a deletion
	bool _deletingFiles = false;
	// Tells the queued calls of the current thread from those of one that was stopped
	int _threadNumber = 0;

	CInterruptableThread _thread{ "Duplicate search" };
};
