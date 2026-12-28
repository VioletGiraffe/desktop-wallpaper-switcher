#include "duplicatefilesearch.h"

DISABLE_COMPILER_WARNINGS
#include <QFileInfo>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <system_error>
#include <utility>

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
	for (size_t i = 0; i < _wpChanger.numImages(); ++i)
		_images.push_back(_wpChanger.image(i));

	const size_t numFiles = _images.size();
	if (_deletingFiles)
		_continueAfterDeletion = true;
	else
		startReading();

	if (numFiles > 0)
		emit progress(0, numFiles);
}

void DuplicateFileSearch::listCleared()
{
	if (!_running)
		return;

	_thread.requestCancellation();
	_thread.join();
	finish({});
}

void DuplicateFileSearch::aboutToDeleteFiles()
{
	_deletingFiles = true;
	_thread.requestCancellation();
	_thread.join();
	// With no files left to read, the call of onAllFilesRead() is already queued
	_continueAfterDeletion = _running && _nextImage < _images.size();
}

void DuplicateFileSearch::finishedDeletingFiles()
{
	_deletingFiles = false;
	if (std::exchange(_continueAfterDeletion, false))
		startReading();
}

void DuplicateFileSearch::startReading()
{
	_thread.start([this](const std::atomic<bool>& cancellationRequested) { readFiles(cancellationRequested); });
}

void DuplicateFileSearch::readFiles(const std::atomic<bool>& cancellationRequested)
{
	const auto callQueued = [this](auto function) {
		QMetaObject::invokeMethod(this, [this, function, searchNumber = _searchNumber] {
			if (searchNumber == _searchNumber)
				function();
		}, Qt::QueuedConnection);
	};

	while (_nextImage < _images.size())
	{
		if (cancellationRequested)
			return;

		const Image& image = _images[_nextImage];
		if (const qulonglong contentsHash = image.contentsHash(); contentsHash != 0)
		{
			std::filesystem::path path = QFileInfo(image.imageFilePath()).filesystemFilePath();
			std::vector<ImageFile>& files = _filesByContents[contentsHash];
			// Not by comparing paths: one file can have several, such as with other letter case or through a mapped drive
			const auto sameFile = std::ranges::find_if(files, [&path](const ImageFile& file) {
				std::error_code error;
				return std::filesystem::equivalent(file.path, path, error);
			});
			if (sameFile != files.end())
				sameFile->imageIds.push_back(image.id());
			else
				files.push_back({ .path = std::move(path), .imageIds = { image.id() } });
		}

		++_nextImage;
		callQueued([this, numRead = _nextImage, numFiles = _images.size()] { emit progress(numRead, numFiles); });
	}

	callQueued([this] { onAllFilesRead(); });
}

void DuplicateFileSearch::onAllFilesRead()
{
	_thread.join();

	// The images whose files are being deleted are still in the list. Reading is started again afterwards, which only repeats this call.
	if (_deletingFiles)
	{
		_continueAfterDeletion = true;
		return;
	}

	std::vector<qulonglong> extraCopies;
	for (auto& [contentsHash, files] : _filesByContents)
	{
		// Images may have left the list since the search began. The first file left must not count as an extra copy.
		for (ImageFile& file : files)
			std::erase_if(file.imageIds, [this](qulonglong id) { return !_wpChanger.containsImage(id); });
		std::erase_if(files, [](const ImageFile& file) { return file.imageIds.empty(); });

		for (size_t i = 1; i < files.size(); ++i)
			extraCopies.insert(extraCopies.end(), files[i].imageIds.begin(), files[i].imageIds.end());
	}
	finish(extraCopies);
}

void DuplicateFileSearch::finish(const std::vector<qulonglong>& extraCopies)
{
	++_searchNumber;
	_images.clear();
	_nextImage = 0;
	_filesByContents.clear();
	_continueAfterDeletion = false;
	_running = false;

	emit finished(extraCopies);
}
