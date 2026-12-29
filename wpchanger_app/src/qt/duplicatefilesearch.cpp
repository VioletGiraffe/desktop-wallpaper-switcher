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

namespace {

struct ImageFile
{
	QString path;
	qint64 size;
	std::vector<ImageId> imageIds; // Several if the list has the same file more than once
};

// Two paths can lead to the same file, such as with other letter case or through a mapped drive
bool isSameFile(const ImageFile& a, const ImageFile& b)
{
	std::error_code error;
	return std::filesystem::equivalent(QFileInfo(a.path).filesystemFilePath(), QFileInfo(b.path).filesystemFilePath(), error);
}

class FileComparer
{
public:
	explicit FileComparer(const std::atomic<bool>& cancellationRequested) : _cancellationRequested(cancellationRequested) {}

	// False also if a file cannot be read
	bool haveSameContents(const ImageFile& a, const ImageFile& b)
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

// The files that share their size with another one, grouped by size. In a group, they are in the order of the list.
static std::vector<std::vector<ImageFile>> filesOfSameSize(const std::vector<ListedImage>& images, const std::atomic<bool>& cancellationRequested)
{
	std::vector<ImageFile> files;
	for (const auto& [id, image] : images)
	{
		if (cancellationRequested)
			return {};

		QFileInfo info(image.imageFilePath());
		if (info.isSymLink())
			info.setFile(info.canonicalFilePath()); // On Windows, QFileInfo::size() is 0 for a symbolic link (Qt 6.12.1)
		// Not the size stored in the list: the file may have changed since
		if (info.isFile())
			files.push_back({ .path = image.imageFilePath(), .size = info.size(), .imageIds = { id } });
	}
	std::ranges::stable_sort(files, {}, &ImageFile::size);

	std::vector<std::vector<ImageFile>> groups;
	for (auto groupBegin = files.begin(); groupBegin != files.end(); )
	{
		const auto groupEnd = std::find_if(groupBegin, files.end(), [size = groupBegin->size](const ImageFile& file) { return file.size != size; });
		std::vector<ImageFile> group;
		for (; groupBegin != groupEnd; ++groupBegin)
		{
			if (const auto listedAgain = std::ranges::find(group, groupBegin->path, &ImageFile::path); listedAgain != group.end())
				listedAgain->imageIds.push_back(groupBegin->imageIds.front());
			else
				group.push_back(std::move(*groupBegin));
		}

		if (group.size() > 1)
			groups.push_back(std::move(group));
	}
	return groups;
}

// The sets of files with the same contents. In a set, they are in the order of the list. Empty if cancelled.
static std::vector<std::vector<ImageFile>> findFilesWithCopies(const std::vector<ListedImage>& images,
	const std::function<void(size_t numFilesCompared, size_t numFiles)>& reportProgress, const std::atomic<bool>& cancellationRequested)
{
	const std::vector<std::vector<ImageFile>> groups = filesOfSameSize(images, cancellationRequested);
	size_t numFiles = 0, numFilesCompared = 0;
	for (const auto& group : groups)
		numFiles += group.size();
	if (numFiles > 0)
		reportProgress(0, numFiles);

	FileComparer comparer(cancellationRequested);
	std::vector<std::vector<ImageFile>> filesWithCopies;
	for (const auto& group : groups)
	{
		std::vector<std::vector<ImageFile>> filesByContents;
		for (const ImageFile& file : group)
		{
			const auto copies = std::ranges::find_if(filesByContents, [&](const auto& files) { return comparer.haveSameContents(files.front(), file); });
			if (cancellationRequested)
				return {};

			if (copies == filesByContents.end())
				filesByContents.push_back({ file });
			else if (const auto sameFile = std::ranges::find_if(*copies, [&](const ImageFile& other) { return isSameFile(other, file); }); sameFile != copies->end())
				sameFile->imageIds.insert(sameFile->imageIds.end(), file.imageIds.begin(), file.imageIds.end());
			else
				copies->push_back(file);

			reportProgress(++numFilesCompared, numFiles);
		}

		for (auto& files : filesByContents)
			if (files.size() > 1)
				filesWithCopies.push_back(std::move(files));
	}
	return filesWithCopies;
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

void DuplicateFileSearch::listCleared()
{
	if (!_running)
		return;

	stopThread();
	_running = false;
	emit cancelled();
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
		const std::vector<std::vector<ImageFile>> filesWithCopies = findFilesWithCopies(images, reportProgress, cancellationRequested);
		if (cancellationRequested)
			return;

		std::vector<ImagesByFile> imagesOfCopies;
		for (const auto& files : filesWithCopies)
		{
			ImagesByFile& imagesByFile = imagesOfCopies.emplace_back();
			for (const ImageFile& file : files)
				imagesByFile.push_back(file.imageIds);
		}
		callQueued([this, imagesOfCopies = std::move(imagesOfCopies)] { onAllFilesCompared(imagesOfCopies); });
	});
}

void DuplicateFileSearch::stopThread()
{
	_thread.requestCancellation();
	_thread.join();
	++_threadNumber;
}

void DuplicateFileSearch::onAllFilesCompared(std::vector<ImagesByFile> filesWithCopies)
{
	_thread.join();
	_running = false;

	std::vector<ImageId> extraCopies;
	for (ImagesByFile& imagesByFile : filesWithCopies)
	{
		// Images may have left the list since the search began. The first file left must not count as an extra copy.
		for (std::vector<ImageId>& imageIds : imagesByFile)
			std::erase_if(imageIds, [this](ImageId id) { return !_wpChanger.containsImage(id); });
		std::erase_if(imagesByFile, [](const std::vector<ImageId>& imageIds) { return imageIds.empty(); });

		for (size_t i = 1; i < imagesByFile.size(); ++i)
			extraCopies.insert(extraCopies.end(), imagesByFile[i].begin(), imagesByFile[i].end());
	}
	emit finished(extraCopies);
}
