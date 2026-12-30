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

bool WallpaperChanger::containsImage(ImageId id) const
{
	return _imageList.find(id) != nullptr;
}

std::optional<ImageId> WallpaperChanger::idByPath(const QString& path) const
{
	for (const auto& [id, image] : _imageList.images())
		if (image.imageFilePath().compare(path, PathCaseSensitivity) == 0)
			return id;

	return {};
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

const chunked_deque<ListedImage>& WallpaperChanger::images() const
{
	return _imageList.images();
}

const Image& WallpaperChanger::image(ImageId id) const
{
	static const Image noImage;
	const Image* image = _imageList.find(id);
	assert_and_return_r(image, noImage);
	return *image;
}

bool WallpaperChanger::setWallpaper(ImageId id, bool addToHistory /*= true*/)
{
	assert_and_return_r(containsImage(id), false);

	// Even if this fails, so that switching in order does not get stuck on an image that cannot be set
	_nextInOrder = _imageList.following(id);

	const bool succ = setDesktopWallpaper(image(id).imageFilePath(), image(id).stretchMode());

	if (succ)
	{
		invokeCallback(&WallpaperWatcher::wallpaperChanged, id);
		startCountdown(interval());

		_currentWallpaper = id;
		if (addToHistory)
			_previousWallPapers.addLatest(id);
	}
	else
		qDebug() << "Failed to set wallpaper " << image(id).imageFilePath();

	savePosition();
	return succ;
}

std::vector<ImageId> WallpaperChanger::deleteImagesFromDisk(const std::vector<ImageId>& ids, DeletionMode mode)
{
	if (++_numDeletionsInProgress == 1)
		invokeCallback(&WallpaperWatcher::aboutToDeleteFiles);

	std::vector<ImageId> failedIds = _imageList.deleteFilesFromDisk(ids, mode);
	if (--_numDeletionsInProgress == 0)
		invokeCallback(&WallpaperWatcher::finishedDeletingFiles);
	return failedIds;
}

void WallpaperChanger::removeImages(const std::vector<ImageId>& ids)
{
	_imageList.removeImages(ids);
}

// Remove non-existent entries from list
void WallpaperChanger::removeNonexistentEntries()
{
	std::vector<ImageId> toRemove;
	for (const auto& [id, image] : images())
		if (!imageExists(id))
			toRemove.push_back(id);

	_imageList.removeImages(toRemove);
}

size_t WallpaperChanger::numImages() const
{
	return _imageList.images().size();
}

// Returns true if image physically exists on disk
bool WallpaperChanger::imageExists(ImageId id) const
{
	return QFileInfo::exists(image(id).imageFilePath());
}

void WallpaperChanger::setStretchMode(ImageId id, WPOPTIONS mode)
{
	if (image(id).stretchMode() == mode)
		return;

	_imageList.setStretchMode(id, mode);

	// Not setWallpaper(): the countdown, the history and the switching order stay as they are
	if (_currentWallpaper == id && !setDesktopWallpaper(image(id).imageFilePath(), mode))
		qDebug() << "Failed to set wallpaper " << image(id).imageFilePath();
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

	if (const std::optional<ImageId> current = idByPath(currentPath))
	{
		_currentWallpaper = current;
		_nextInOrder = _imageList.following(*current);
		_previousWallPapers.addLatest(*current);
		invokeCallback(&WallpaperWatcher::wallpaperChanged, *current);
	}
	else if (const std::optional<ImageId> next = idByPath(nextPath))
		_nextInOrder = next;
	else if (!images().empty())
		_nextInOrder = images().front().id;

	savePosition();
	return numDamagedEntries;
}

void WallpaperChanger::savePosition() const
{
	const auto pathOrEmpty = [this](std::optional<ImageId> id) { return id ? image(*id).imageFilePath() : QString(); };

	CSettings s;
	s.setValue(SETTINGS_CURRENT_WALLPAPER, pathOrEmpty(_currentWallpaper));
	s.setValue(SETTINGS_NEXT_WALLPAPER, pathOrEmpty(_nextInOrder));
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

std::optional<ImageId> WallpaperChanger::currentWallpaper() const
{
	return _currentWallpaper;
}

void WallpaperChanger::enableListUpdateCallbacks(bool enable /* = true*/)
{
	_bUpdatesEnabled = enable;
}

void WallpaperChanger::imageAdded(ImageId id)
{
	if (!_nextInOrder)
	{
		_nextInOrder = id;
		savePosition();
	}

	if (_bUpdatesEnabled)
		invokeCallback(&WallpaperWatcher::listChanged);
}

void WallpaperChanger::imageAboutToBeRemoved(ImageId id)
{
	if (_currentWallpaper == id)
		_currentWallpaper.reset();
	if (_nextInOrder == id)
		_nextInOrder = _imageList.following(id);
}

void WallpaperChanger::listChanged()
{
	removeObsoleteImagesFromHistory();
	savePosition();

	if (_bUpdatesEnabled)
		invokeCallback(&WallpaperWatcher::listChanged);
}

void WallpaperChanger::listCleared()
{
	_currentWallpaper.reset();
	_nextInOrder.reset();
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
	std::vector<ImageId> newHistory;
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
		const ImageId next = randomize ? images()[(((size_t)rand() << 16) | rand()) % numImages()].id : _nextInOrder.value_or(images().front().id);
		_previousWallPapers.addLatest(next);
		return setWallpaper(next, false);
	}
	else
	{
		// Navigating through previously set wallpapers
		return setWallpaper(_previousWallPapers.navigateForward(), false);
	}
}

void WallpaperChanger::previousWallpaper()
{
	if (!_previousWallPapers.empty() && !_previousWallPapers.isAtBeginning())
		setWallpaper(_previousWallPapers.navigateBack(), false);
}
