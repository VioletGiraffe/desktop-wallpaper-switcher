#ifndef WALLPAPERCHANGER_H
#define WALLPAPERCHANGER_H

#include "compiler/compiler_warnings_control.h"

#include "imagelist.h"
#include "container/chunked_deque.hpp"
#include "historylist/chistorylist.h"

DISABLE_COMPILER_WARNINGS
#include <QElapsedTimer>
#include <QString>
#include <QStringList>
#include <QTimer>
RESTORE_COMPILER_WARNINGS

#include <optional>
#include <vector>

struct WallpaperWatcher {
	virtual void wallpaperChanged(ImageId) {}
	virtual void timeToNextSwitch(size_t) {}
	// After every start and stop, also if nothing changed
	virtual void switchingStateChanged(bool /*active*/) {}
	virtual void listChanged() {}
	virtual void listCleared() {}
	// Image files must not be open between these two calls: Windows neither moves nor deletes an open file
	virtual void aboutToDeleteFiles() {}
	virtual void finishedDeletingFiles() {}
};

class WallpaperChanger : public ImageListWatcher, public CallbackCaller<WallpaperWatcher>
{
public:
	WallpaperChanger();

// Wallpapers
	bool containsImage(ImageId id) const;

	// Adds the file to image list
	bool addImage(const QString& filename, ImgParams params = ImgParams());
	// In the order for switching
	const chunked_deque<ListedImage>& images() const;
	// Requires an image in the list, as do the functions below that take a single id
	const Image& image(ImageId id) const;
	// Sets the image as a wallpaper
	bool setWallpaper(ImageId id, bool addToHistory = true);
	// Returns the images whose files could not be deleted: they stay in the list
	std::vector<ImageId> deleteImagesFromDisk(const std::vector<ImageId>& ids, DeletionMode mode);
	// Only from the list, the files stay
	void removeImages(const std::vector<ImageId>& ids);
	// Remove non-existent entries from list
	void removeNonexistentEntries();

	// Number of images in the list
	size_t numImages() const;
	// Returns true if image physically exists on disk
	bool imageExists(ImageId id) const;

	// Takes effect on the desktop at once if the image is the current wallpaper
	void setStretchMode(ImageId id, WPOPTIONS mode);

	// Whether the list has changed since it was last saved or loaded
	bool isListModified() const;
	bool saveList(const QString& filename);
	// See ImageList::loadList()
	// Restores the saved current wallpaper and the place in the switching order, if the list has these images. Does not set the wallpaper.
	std::optional<size_t> loadList(const QString& filename);


// Settings
	// Interval between wallpaper switching in seconds
	static int interval();

	// The extensions of all formats that Qt can read, except icons and cursors, in lower case, without the dot. Requires a QCoreApplication: Qt looks for its image plugins once.
	static const QStringList& supportedImageFileExtensions();
	static bool isSupportedImageFile(const QString& file);

// Switching
	void startSwitching();
	// Continues the countdown from where it was when the app last ran. Setting a wallpaper afterwards restarts it.
	void startSwitchingWithSavedCountdown();
	void stopSwitching();
	bool nextWallpaper();
	void previousWallpaper();
	// Time left to next switch
	int timeLeft() const;
	// Empty if the current wallpaper is not in the list
	std::optional<ImageId> currentWallpaper() const;

// Notifications
	void enableListUpdateCallbacks(bool enable = true);

private:
	void listCleared() override;
	void imageAdded(ImageId id) override;
	void imageAboutToBeRemoved(ImageId id) override;
	void listChanged() override;

	void onTimeout();

	// The first image with this path
	std::optional<ImageId> idByPath(const QString& path) const;

	// Saves the current wallpaper and the next one in order to the settings.
	// Must be called after every change to either, except in listCleared() and imageAboutToBeRemoved(): listChanged() always follows them.
	void savePosition() const;

	// The current history position stays on its image. If that image is gone, the position moves to the closest earlier one left,
	// or to the first one when there is none.
	void removeObsoleteImagesFromHistory();

private:
	ImageList    _imageList;
	std::optional<ImageId> _currentWallpaper;
	// The image to set next when not switching randomly. Empty after the last image: the next one added is then the next in order.
	std::optional<ImageId> _nextInOrder;
	bool         _bUpdatesEnabled;
	// More than 1 when a deletion is started during another one: moving a file to Trash can process window messages
	int          _numDeletionsInProgress = 0;

// Time
	// List of previously active wallpapers for back/forth navigation
	CHistoryList<ImageId> _previousWallPapers;
	QTimer                   _qTimer;
	QElapsedTimer            _countdownTimer;
	// The part of the interval that had passed before _countdownTimer was started
	int                      _secondsAlreadyCounted = 0;
	int                      _savedSecondsLeft = 0;

private:
	void startCountdown(int secondsLeft);
};

#endif // WALLPAPERCHANGER_H
