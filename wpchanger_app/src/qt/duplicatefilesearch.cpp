#include "duplicatefilesearch.h"

DISABLE_COMPILER_WARNINGS
#include <QFile>
#include <QFileInfo>
#include <QString>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <functional>
#include <string.h>
#include <system_error>
#include <utility>

// Follows links. On Windows, QFileInfo::size() is 0 for a symbolic link (Qt 6.12.1).
static QFileInfo linkTargetInfo(const QString& path)
{
	const QFileInfo info(path);
	return info.isSymLink() ? QFileInfo(info.canonicalFilePath()) : info;
}

bool isUnchangedSinceSearch(const DuplicateFile& file)
{
	const QFileInfo info = linkTargetInfo(file.path);
	return info.isFile() && info.size() == file.size && info.lastModified() == file.modified;
}

namespace {

// Two paths can lead to the same file, such as with other letter case or through a mapped drive
bool isSameFile(const DuplicateFile& a, const DuplicateFile& b)
{
	std::error_code error;
	return std::filesystem::equivalent(QFileInfo(a.path).filesystemFilePath(), QFileInfo(b.path).filesystemFilePath(), error);
}

class FileComparer
{
public:
	explicit FileComparer(const std::atomic<bool>& cancellationRequested) : _cancellationRequested(cancellationRequested) {}

	// False also if a file cannot be read
	bool haveSameContents(const DuplicateFile& a, const DuplicateFile& b)
	{
		QFile fileA(a.path), fileB(b.path);
		if (!fileA.open(QIODevice::ReadOnly | QIODevice::Unbuffered) || !fileB.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
			return false;

		const qint64 size = fileA.size();
		if (fileB.size() != size)
			return false;

		for (qint64 position = 0; position < size; )
		{
			if (_cancellationRequested)
				return false;

			const qint64 blockSize = position == 0 ? FirstBlockSize : BlockSize;
			const qint64 bytesRead = fileA.read(_bufferA.data(), blockSize);
			if (bytesRead <= 0 || fileB.read(_bufferB.data(), blockSize) != bytesRead || ::memcmp(_bufferA.data(), _bufferB.data(), size_t(bytesRead)) != 0)
				return false;
			position += bytesRead;
		}
		return true;
	}

private:
	// Most different files differ here already. Matters for a large group, such as BMP files of the same dimensions.
	static constexpr qint64 FirstBlockSize = 64 * 1024;
	static constexpr qint64 BlockSize = 1024 * 1024;

	const std::atomic<bool>& _cancellationRequested;
	std::vector<char> _bufferA = std::vector<char>(size_t(BlockSize));
	std::vector<char> _bufferB = std::vector<char>(size_t(BlockSize));
};

} // namespace

// The files that share their size with another one, grouped by size, the largest first. In a group, they are in the order of the list.
static std::vector<std::vector<DuplicateFile>> filesOfSameSize(const std::vector<ListedImage>& images, const std::atomic<bool>& cancellationRequested)
{
	std::vector<DuplicateFile> files;
	for (const auto& [id, image] : images)
	{
		if (cancellationRequested)
			return {};

		// Not the size stored in the list: the file may have changed since
		if (const QFileInfo info = linkTargetInfo(image.imageFilePath()); info.isFile())
			files.push_back({ .path = image.imageFilePath(), .size = info.size(), .modified = info.lastModified(), .imageIds = { id } });
	}
	std::ranges::stable_sort(files, std::ranges::greater{}, &DuplicateFile::size);

	std::vector<std::vector<DuplicateFile>> groups;
	for (auto groupBegin = files.begin(); groupBegin != files.end(); )
	{
		const auto groupEnd = std::find_if(groupBegin, files.end(), [size = groupBegin->size](const DuplicateFile& file) { return file.size != size; });
		std::vector<DuplicateFile> group;
		for (; groupBegin != groupEnd; ++groupBegin)
		{
			if (const auto listedAgain = std::ranges::find(group, groupBegin->path, &DuplicateFile::path); listedAgain != group.end())
				listedAgain->imageIds.push_back(groupBegin->imageIds.front());
			else
				group.push_back(std::move(*groupBegin));
		}

		if (group.size() > 1)
			groups.push_back(std::move(group));
	}
	return groups;
}

// Empty if cancelled
static std::vector<DuplicateSet> findDuplicateSets(const std::vector<ListedImage>& images,
	const std::function<void(size_t numFilesCompared, size_t numFiles)>& reportProgress, const std::atomic<bool>& cancellationRequested)
{
	const std::vector<std::vector<DuplicateFile>> groups = filesOfSameSize(images, cancellationRequested);
	size_t numFiles = 0, numFilesCompared = 0;
	for (const auto& group : groups)
		numFiles += group.size();
	if (numFiles > 0)
		reportProgress(0, numFiles);

	FileComparer comparer(cancellationRequested);
	std::vector<DuplicateSet> sets;
	for (const auto& group : groups)
	{
		std::vector<std::vector<DuplicateFile>> filesByContents;
		for (const DuplicateFile& file : group)
		{
			const auto copies = std::ranges::find_if(filesByContents, [&](const auto& files) { return comparer.haveSameContents(files.front(), file); });
			if (cancellationRequested)
				return {};

			if (copies == filesByContents.end())
				filesByContents.push_back({ file });
			else if (const auto sameFile = std::ranges::find_if(*copies, [&](const DuplicateFile& other) { return isSameFile(other, file); }); sameFile != copies->end())
				sameFile->imageIds.insert(sameFile->imageIds.end(), file.imageIds.begin(), file.imageIds.end());
			else
				copies->push_back(file);

			reportProgress(++numFilesCompared, numFiles);
		}

		for (auto& files : filesByContents)
			if (files.size() > 1)
				sets.push_back(std::move(files));
	}
	return sets;
}

DuplicateFileSearch::DuplicateFileSearch(WallpaperChanger& wpChanger, QObject* parent) :
	QObject(parent),
	_wpChanger(wpChanger)
{
	_wpChanger.addSubscriber(this);
}

DuplicateFileSearch::~DuplicateFileSearch()
{
	_wpChanger.removeSubscriber(this);
}

void DuplicateFileSearch::start()
{
	if (_running)
		return;

	_running = true;
	if (!_deletingFiles)
		startThread();
}

void DuplicateFileSearch::cancel()
{
	if (!_running)
		return;

	stopThread();
	_running = false;
	emit cancelled();
}

void DuplicateFileSearch::listCleared()
{
	cancel();
}

void DuplicateFileSearch::aboutToDeleteFiles()
{
	_deletingFiles = true;
	stopThread();
}

void DuplicateFileSearch::finishedDeletingFiles()
{
	_deletingFiles = false;
	if (_running)
		startThread();
}

void DuplicateFileSearch::startThread()
{
	std::vector<ListedImage> images;
	for (const ListedImage& image : _wpChanger.images())
		images.push_back(image);

	_thread.start([this, threadNumber = _threadNumber, images = std::move(images)](const std::atomic<bool>& cancellationRequested) {
		const auto callQueued = [this, threadNumber](auto function) {
			QMetaObject::invokeMethod(this, [this, threadNumber, function = std::move(function)] {
				if (threadNumber == _threadNumber)
					function();
			}, Qt::QueuedConnection);
		};

		const auto reportProgress = [&](size_t numFilesCompared, size_t numFiles) {
			callQueued([this, numFilesCompared, numFiles] { emit progress(numFilesCompared, numFiles); });
		};
		std::vector<DuplicateSet> sets = findDuplicateSets(images, reportProgress, cancellationRequested);
		if (!cancellationRequested)
			callQueued([this, sets = std::move(sets)] { onAllFilesCompared(sets); });
	});
}

void DuplicateFileSearch::stopThread()
{
	_thread.requestCancellation();
	_thread.join();
	++_threadNumber;
}

void DuplicateFileSearch::onAllFilesCompared(std::vector<DuplicateSet> sets)
{
	_thread.join();
	_running = false;

	// Images may have left the list since the search began
	for (DuplicateSet& files : sets)
	{
		for (DuplicateFile& file : files)
			std::erase_if(file.imageIds, [this](ImageId id) { return !_wpChanger.containsImage(id); });
		std::erase_if(files, [](const DuplicateFile& file) { return file.imageIds.empty(); });
	}
	std::erase_if(sets, [](const DuplicateSet& files) { return files.size() < 2; });
	emit finished(sets);
}
