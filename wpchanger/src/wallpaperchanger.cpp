#include "wallpaperchanger.h"
#include "settings.h"
#include "settings/csettings.h"
#include "assert/advanced_assert.h"

DISABLE_COMPILER_WARNINGS
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStringList>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <cstdlib>
#include <time.h>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <Windows.h>
#pragma comment(lib, "user32.lib")
#endif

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

	invokeCallback(&WallpaperWatcher::timeToNextSwitch, interval() - 1);

	_imageList.addSubscriber(this);
}

WallpaperChanger& WallpaperChanger::instance()
{
	static WallpaperChanger inst;
	return inst;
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

QImage WallpaperChanger::createQImage( size_t idx ) const
{
	if (idx < _imageList.size ())
		return _imageList[idx].constructQImageObject();
	else
		return QImage();
}

const Image& WallpaperChanger::image( size_t idx ) const
{
	return _imageList[idx];
}

bool WallpaperChanger::setWallpaper( size_t idx, bool addToHistory /*= true*/ )
{
	// Even if this fails, so that switching in order does not get stuck on an image that cannot be set
	_nextIndexInOrder = idx + 1;

	const bool succ = setWallpaperImpl(idx);

	if (succ)
	{
		startCountdown(interval());

		_currentWPId = _imageList[idx].id();
		if (addToHistory)
			_previousWallPapers.addLatest(_currentWPId);
	}
	else
		qDebug() << "Failed to set wallpaper " << normalizeFileName(image(idx).imageFilePath());

	savePosition();
	return succ;
}

// Delete images from disk by IDs
std::vector<qulonglong> WallpaperChanger::deleteImagesFromDisk(const std::vector<qulonglong> &batchIDs, DeletionMode mode)
{
	std::vector<size_t> batchIndexes;
	for (auto id = batchIDs.begin(); id != batchIDs.end(); ++id)
	{
		auto index = _indexById.find(*id);
		if (index != _indexById.end())
			batchIndexes.push_back(index->second);
	}

	invokeCallback(&WallpaperWatcher::aboutToDeleteFiles);
	std::vector<qulonglong> failedIds = _imageList.deleteFilesFromDisk(batchIndexes, mode);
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
	_imageList.setStretchMode(idx, mode);
}

bool WallpaperChanger::isListModified() const
{
	return _imageList.isModified();
}

bool WallpaperChanger::saveList(const QString &filename)
{
	return _imageList.saveList(filename);
}

bool WallpaperChanger::loadList(const QString &filename)
{
	// Read before loading, which overwrites them
	const QString currentPath = CSettings().value(SETTINGS_CURRENT_WALLPAPER).toString();
	const QString nextPath = CSettings().value(SETTINGS_NEXT_WALLPAPER).toString();

	if (!_imageList.loadList(filename))
		return false;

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
	return true;
}

void WallpaperChanger::savePosition() const
{
	const auto pathOrEmpty = [this](size_t index) { return index < _imageList.size() ? _imageList[index].imageFilePath() : QString(); };

	CSettings s;
	s.setValue(SETTINGS_CURRENT_WALLPAPER, pathOrEmpty(currentWallpaper()));
	s.setValue(SETTINGS_NEXT_WALLPAPER, pathOrEmpty(_nextIndexInOrder));
}

void WallpaperChanger::setInterval(int seconds)
{
	CSettings().setValue(SETTINGS_INTERVAL, seconds);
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

bool WallpaperChanger::stopped() const
{
	return _qTimer.isActive();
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

// Sets the image as a wallpaper
bool WallpaperChanger::setWallpaperImpl(size_t idx)
{
	const QString normPath = normalizeFileName(image(idx).imageFilePath());

#ifdef _WIN32
	{
		QSettings settings("HKEY_CURRENT_USER\\Control Panel\\Desktop", QSettings::NativeFormat);
		if (settings.value("TileWallpaper", "0") != "0")
		{
			Sleep(100);
			settings.setValue("TileWallpaper", "0");
		}
		settings.setValue("WallpaperStyle", image(idx).stretchMode() == CENTERED ? "0" : "6");
	}

	const BOOL succ =  SystemParametersInfoW(SPI_SETDESKWALLPAPER, 1, (void*)normPath.utf16(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
	if (succ)
		invokeCallback(&WallpaperWatcher::wallpaperChanged, idx);

	return succ != 0;
#else
#pragma warning "Setting wallpaper is not implemented for this platform"
#if defined __linux__
#elif defined __APPLE__
#else
#error unkown platform
#endif
	return false;
#endif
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

QString WallpaperChanger::normalizeFileName( QString filename )
{
#ifdef _WIN32
	return filename.replace('/', "\\");
#else
	return filename;
#endif
}

bool WallpaperChanger::isSupportedImageFile( const QString& file )
{
	bool supported = false;
	QString fileToLower (file.toLower());
	if (fileToLower.contains(".jpg")  ||
		fileToLower.contains(".jpeg") ||
		fileToLower.contains(".bmp")  ||
		fileToLower.contains(".png")  ||
		fileToLower.contains(".gif") ||
		fileToLower.contains(".tif")  ||
		fileToLower.contains(".tiff")
		)
	{
		supported = true;
	}

	return supported;
}

//Switching
void WallpaperChanger::startSwitching ()
{
	startCountdown(interval());
	_qTimer.start();
}

void WallpaperChanger::startSwitchingWithSavedCountdown()
{
	const int savedSecondsLeft = CSettings().value(SETTINGS_TIME_TO_SWITCH, interval()).toInt();
	// The interval may have been shortened since
	startCountdown(std::clamp(savedSecondsLeft, 0, interval()));
	_qTimer.start();
}

void WallpaperChanger::stopSwitching ()
{
	_qTimer.stop();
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
