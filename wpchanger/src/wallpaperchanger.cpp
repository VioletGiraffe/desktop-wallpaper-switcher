#include "wallpaperchanger.h"
#include "desktopwallpaper.h"
#include "settings.h"
#include "settings/csettings.h"
#include "assert/advanced_assert.h"

DISABLE_COMPILER_WARNINGS
#include <QByteArray>
#include <QDebug>
#include <QFileInfo>
#include <QImageReader>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <cstdlib>
#include <time.h>
#include <utility>
#include <vector>

#define TIMER_INTERVAL 1000

WallpaperChanger::WallpaperChanger():
	_currentWPId(invalid_id),
	_bUpdatesEnabled(true)
{
	_qTimer.setInterval(TIMER_INTERVAL);
	_qTimer.setSingleShot(false);
	QObject::connect(&_qTimer, &QTimer::timeout, [this]() {
		onTimeout();
	});

	srand((unsigned int)time(nullptr));

	_imageList.addSubscriber(this);
}

bool WallpaperChanger::containsImage(qulonglong id) const
{
	return _indexById.count(id) > 0;
}

size_t WallpaperChanger::indexByID(qulonglong id) const
{
	assert_and_return_r(_indexById.count(id) > 0, invalid_index);
	return _indexById.at(id);
}

qulonglong WallpaperChanger::idByIndex(size_t index) const
{
	for (auto it = _indexById.begin(); it != _indexById.end(); ++it)
	{
		if (it->second == index)
			return it->first;
	}

	return invalid_index;

}

size_t WallpaperChanger::indexByPath(const QString& path) const
{
	for (size_t index = 0; index < _imageList.size(); ++index)
		if (_imageList[index].imageFilePath() == path)
			return index;

	return invalid_index;
}

bool WallpaperChanger::addImage(const QString &filename, ImgParams params /* = ImgParams() */)
{
	Image img (filename, params);
	if (img.isValidImage ())
	{
		_imageList.addImage(img);
		return true;
	}
	else
		return false;
}

const Image& WallpaperChanger::image( size_t idx ) const
{
	return _imageList[idx];
}

bool WallpaperChanger::setWallpaper( size_t idx, bool addToHistory /*= true*/ )
{
	// Even if this fails, so that switching in order does not get stuck on an image that cannot be set
	_nextIndexInOrder = idx + 1;

	const bool succ = setDesktopWallpaper(image(idx).imageFilePath(), image(idx).stretchMode());

	if (succ)
	{
		invokeCallback(&WallpaperWatcher::wallpaperChanged, idx);
		startCountdown(interval());

		_currentWPId = _imageList[idx].id();
		if (addToHistory)
			_previousWallPapers.addLatest(_currentWPId);
	}
	else
		qDebug() << "Failed to set wallpaper " << image(idx).imageFilePath();

	savePosition();
	return succ;
}

// Delete images from disk by IDs
std::vector<qulonglong> WallpaperChanger::deleteImagesFromDisk(const std::vector<qulonglong> &batchIDs, DeletionMode mode)
{
	if (++_numDeletionsInProgress == 1)
		invokeCallback(&WallpaperWatcher::aboutToDeleteFiles);

	std::vector<size_t> batchIndexes;
	for (auto id = batchIDs.begin(); id != batchIDs.end(); ++id)
	{
		auto index = _indexById.find(*id);
		if (index != _indexById.end())
			batchIndexes.push_back(index->second);
	}

	std::vector<qulonglong> failedIds = _imageList.deleteFilesFromDisk(batchIndexes, mode);
	if (--_numDeletionsInProgress == 0)
		invokeCallback(&WallpaperWatcher::finishedDeletingFiles);
	return failedIds;
}

// Remove batch of images from the list by their IDs
void WallpaperChanger::removeImages(const std::vector<qulonglong> &batchIDs)
{
	std::vector<size_t> batchIndexes;
	for (auto id = batchIDs.begin(); id != batchIDs.end(); ++id)
	{
		auto index = _indexById.find(*id);
		if (index != _indexById.end())
			batchIndexes.push_back(index->second);
	}

	_imageList.removeImages(batchIndexes);
}

// Remove non-existent entries from list
void WallpaperChanger::removeNonexistentEntries()
{
	std::vector<size_t> toRemove;
	for (size_t i = 0; i < numImages(); ++i)
		if (!imageExists(i))
			toRemove.push_back(i);

	_imageList.removeImages(toRemove);
}

size_t WallpaperChanger::numImages() const
{
	return _imageList.size();
}

// Returns true if image physically exists on disk
bool WallpaperChanger::imageExists(size_t index) const
{
	return index < numImages() && QFileInfo(_imageList[index].imageFilePath()).exists();
}

void WallpaperChanger::setStretchMode(size_t idx, WPOPTIONS mode)
{
	if (image(idx).stretchMode() == mode)
		return;

	_imageList.setStretchMode(idx, mode);

	// Not setWallpaper(): the countdown, the history and the switching order stay as they are
	if (idx == currentWallpaper() && !setDesktopWallpaper(image(idx).imageFilePath(), mode))
		qDebug() << "Failed to set wallpaper " << image(idx).imageFilePath();
}

bool WallpaperChanger::isListModified() const
{
	return _imageList.isModified();
}

bool WallpaperChanger::saveList(const QString &filename)
{
	return _imageList.saveList(filename);
}

std::optional<size_t> WallpaperChanger::loadList(const QString &filename)
{
	// Read before loading, which overwrites them
	const QString currentPath = CSettings().value(SETTINGS_CURRENT_WALLPAPER).toString();
	const QString nextPath = CSettings().value(SETTINGS_NEXT_WALLPAPER).toString();

	const std::optional<size_t> numDamagedEntries = _imageList.loadList(filename);
	if (!numDamagedEntries)
		return {};

	if (const size_t currentIndex = indexByPath(currentPath); currentIndex != invalid_index)
	{
		_currentWPId = _imageList[currentIndex].id();
		_nextIndexInOrder = currentIndex + 1;
		_previousWallPapers.addLatest(_currentWPId);
		invokeCallback(&WallpaperWatcher::wallpaperChanged, currentIndex);
	}
	else if (const size_t nextIndex = indexByPath(nextPath); nextIndex != invalid_index)
		_nextIndexInOrder = nextIndex;

	savePosition();
	return numDamagedEntries;
}

void WallpaperChanger::savePosition() const
{
	const auto pathOrEmpty = [this](size_t index) { return index < _imageList.size() ? _imageList[index].imageFilePath() : QString(); };

	CSettings s;
	s.setValue(SETTINGS_CURRENT_WALLPAPER, pathOrEmpty(currentWallpaper()));
	s.setValue(SETTINGS_NEXT_WALLPAPER, pathOrEmpty(_nextIndexInOrder));
}

int WallpaperChanger::interval()
{
	return CSettings().value(SETTINGS_INTERVAL, SETTINGS_DEFAULT_INTERVAL).toInt();
}


int WallpaperChanger::timeLeft() const
{
	const qint64 t = interval() - _secondsAlreadyCounted - _countdownTimer.elapsed() / 1000;
	return t >= 0 ? static_cast<int>(t) : 0;
}

void WallpaperChanger::startCountdown(int secondsLeft)
{
	_secondsAlreadyCounted = interval() - secondsLeft;
	_countdownTimer.start();
}

// Index of the currently set wallpaper (size_t_max if none from the list is set)
size_t WallpaperChanger::currentWallpaper() const
{
	return _indexById.count(_currentWPId) > 0 ? _indexById.at(_currentWPId) : invalid_index;
}

void WallpaperChanger::enableListUpdateCallbacks(bool enable /* = true*/)
{
	_bUpdatesEnabled = enable;
}

// Signal that image list has changed
void WallpaperChanger::listChanged(size_t addedIndex)
{
	if (addedIndex != invalid_index)
	{
		_indexById[_imageList[addedIndex].id()] = addedIndex;
		if (addedIndex == _nextIndexInOrder)
			savePosition();
	}
	else
	{
		decltype(_indexById) newIndexById;
		// Switching in order continues with the same image, or with the first one left after it: the images left keep their order
		size_t newNextIndexInOrder = 0;
		for (size_t index = 0; index < _imageList.size(); ++index)
		{
			const qulonglong id = _imageList[index].id();
			newIndexById[id] = index;
			if (containsImage(id) && indexByID(id) < _nextIndexInOrder)
				++newNextIndexInOrder;
		}
		_indexById = std::move(newIndexById);
		_nextIndexInOrder = newNextIndexInOrder;

		removeObsoleteImagesFromHistory();
		savePosition();
	}

	if (_bUpdatesEnabled)
		invokeCallback(&WallpaperWatcher::listChanged, invalid_index);
}

// Signal that image list has been cleared
void WallpaperChanger::listCleared()
{
	_indexById.clear();
	_currentWPId = invalid_id;
	_nextIndexInOrder = 0;
	_previousWallPapers.clear();

	if (_bUpdatesEnabled)
		invokeCallback(&WallpaperWatcher::listCleared);
}

void WallpaperChanger::onTimeout()
{
	const int t = timeLeft();
	if (t == 0)
	{
		startCountdown(interval());
		// Limited: when no image can be set, the next attempts wait for the next interval
		for (size_t attempt = 0; attempt < numImages() && !nextWallpaper(); ++attempt);
	}

	// Not on every tick: each save writes to the disk or the registry
	static constexpr int SavePeriodSeconds = 10;
	if (const int secondsLeft = timeLeft(); std::abs(secondsLeft - _savedSecondsLeft) >= SavePeriodSeconds)
	{
		CSettings().setValue(SETTINGS_TIME_TO_SWITCH, secondsLeft);
		_savedSecondsLeft = secondsLeft;
	}

	invokeCallback(&WallpaperWatcher::timeToNextSwitch, t);
}

void WallpaperChanger::removeObsoleteImagesFromHistory()
{
	std::vector<qulonglong> newHistory;
	size_t newCurrentIndex = 0;
	for (size_t i = 0; i < _previousWallPapers.size(); ++i)
	{
		if (!containsImage(_previousWallPapers[i]))
			continue;

		if (i <= _previousWallPapers.currentIndex())
			newCurrentIndex = newHistory.size();
		newHistory.push_back(_previousWallPapers[i]);
	}

	_previousWallPapers.assign(newHistory);
	if (!newHistory.empty())
		_previousWallPapers.setCurrentIndex(newCurrentIndex);
}

const QStringList& WallpaperChanger::supportedImageFileExtensions()
{
	static const QStringList extensions = [] {
		QStringList result;
		for (const QByteArray& format : QImageReader::supportedImageFormats())
			if (format != "ico" && format != "cur" && format != "icns")
				result.push_back(QString::fromLatin1(format));
		return result;
	}();
	return extensions;
}

bool WallpaperChanger::isSupportedImageFile(const QString& file)
{
	return supportedImageFileExtensions().contains(QFileInfo(file).suffix(), Qt::CaseInsensitive);
}

//Switching
void WallpaperChanger::startSwitching ()
{
	startCountdown(interval());
	_qTimer.start();
	invokeCallback(&WallpaperWatcher::switchingStateChanged, true);
}

void WallpaperChanger::startSwitchingWithSavedCountdown()
{
	const int savedSecondsLeft = CSettings().value(SETTINGS_TIME_TO_SWITCH, interval()).toInt();
	// The interval may have been shortened since
	startCountdown(std::clamp(savedSecondsLeft, 0, interval()));
	_qTimer.start();
	invokeCallback(&WallpaperWatcher::switchingStateChanged, true);
}

void WallpaperChanger::stopSwitching ()
{
	_qTimer.stop();
	invokeCallback(&WallpaperWatcher::switchingStateChanged, false);
}

bool WallpaperChanger::nextWallpaper()
{
	if (numImages() <= 0)
		return true;

	if (_previousWallPapers.empty() || _previousWallPapers.isAtEnd())
	{
		// Choosing new wallpaper
		const bool randomize = CSettings().value(SETTINGS_RANDOMIZE, SETTINGS_DEFAULT_RANDOMIZE).toBool();
		size_t newWpIndex = invalid_index;
		if (randomize)
			newWpIndex = (((size_t)rand() << 16) | rand()) % _imageList.size();
		else
			newWpIndex = _nextIndexInOrder < _imageList.size() ? _nextIndexInOrder : 0;
		_previousWallPapers.addLatest(_imageList[newWpIndex].id());
		return setWallpaper(newWpIndex, false);
	}
	else
	{
		// Navigating through previously set wallpapers
		return setWallpaper(indexByID(_previousWallPapers.navigateForward()), false);
	}
}

void WallpaperChanger::previousWallpaper()
{
	if (!_previousWallPapers.empty() && !_previousWallPapers.isAtBeginning())
		setWallpaper(indexByID(_previousWallPapers.navigateBack()), false);
}
