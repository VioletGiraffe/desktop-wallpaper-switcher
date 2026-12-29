#pragma once

#include "wallpaperchanger.h"
#include "compiler/compiler_warnings_control.h"
#include "threading/cinterruptablethread.h"

DISABLE_COMPILER_WARNINGS
#include <QDateTime>
#include <QObject>
#include <QString>
RESTORE_COMPILER_WARNINGS

#include <vector>

struct DuplicateFile
{
	QString path;
	qint64 size;
	QDateTime modified;
	std::vector<ImageId> imageIds; // Several if the list has the same file more than once
};

// Two paths can lead to the same file, such as with other letter case or through a mapped drive. Accesses the disk if they are not equal.
bool isSameFile(const QString& pathA, const QString& pathB);

// False if the file was edited or replaced since the search, or no longer exists
bool isUnchangedSinceSearch(const DuplicateFile& file);

// At least two files with the same contents, in the order of the list
using DuplicateSet = std::vector<DuplicateFile>;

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
	// Does nothing unless a search is running. Waits for the block that is being read.
	void cancel();

signals:
	// Only counts the files that have to be compared. Not emitted if there are none.
	void progress(size_t numFilesCompared, size_t numFiles);
	// The largest files come first
	void finished(const std::vector<DuplicateSet>& sets);
	// The search ended early, through cancel() or because another list was loaded
	void cancelled();

private:
	void listCleared() override;
	void aboutToDeleteFiles() override;
	void finishedDeletingFiles() override;

	void startThread();
	// Afterwards the thread has no file open, and nothing it has reported arrives any more
	void stopThread();
	void onAllFilesCompared(std::vector<DuplicateSet> sets);

private:
	WallpaperChanger& _wpChanger;
	bool _running = false; // Also while the thread is stopped for a deletion
	bool _deletingFiles = false;
	// Tells the queued calls of the current thread from those of one that was stopped
	int _threadNumber = 0;

	CInterruptableThread _thread{ "Duplicate search" };
};
