#ifndef WALLPAPERCHANGER_H
#define WALLPAPERCHANGER_H

#include "compiler/compiler_warnings_control.h"

#include "imagelist.h"
#include "historylist/chistorylist.h"

DISABLE_COMPILER_WARNINGS
#include <QElapsedTimer>
#include <QString>
#include <QStringList>
#include <QTimer>
RESTORE_COMPILER_WARNINGS

#include <map>
#include <optional>

struct WallpaperWatcher {
	virtual void wallpaperChanged(size_t) {}
	virtual void timeToNextSwitch(size_t) {}
	// After every start and stop, also if nothing changed
	virtual void switchingStateChanged(bool /*active*/) {}
	virtual void listChanged(size_t) {}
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
	bool containsImage(qulonglong id) const;
	// Requires an ID of an image in the list
	size_t indexByID(qulonglong id) const;
	qulonglong idByIndex(size_t index) const;

	// Adds the file to image list
	bool addImage(const QString& filename, ImgParams params = ImgParams());
	// Returns Image by its index in the list
	const Image &image(size_t idx) const;
	// Sets the image as a wallpaper
	bool setWallpaper(size_t idx, bool addToHistory = true);
	// Delete images from disk by IDs. Returns the IDs of those that could not be deleted: they stay in the list.
	std::vector<qulonglong /*ids*/> deleteImagesFromDisk(const std::vector<qulonglong /*ids*/>& batch, DeletionMode mode);
	// Remove batch of images from the list by their IDs
	void removeImages(const std::vector<qulonglong /*ids*/>& batch);
	// Remove non-existent entries from list
	void removeNonexistentEntries();

	// Number of images in the list
	size_t numImages() const;
	// Returns true if image physically exists on disk
	bool imageExists(size_t index) const;

	// Takes effect on the desktop at once if the image is the current wallpaper
	void setStretchMode(size_t idx, WPOPTIONS mode);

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
	// Index of the currently set wallpaper (size_t_max if none from the list is set)
	size_t currentWallpaper() const;

// Notifications
	void enableListUpdateCallbacks(bool enable = true);

// Listeners
	// Signal that image list has changed
	void listChanged(size_t addedIndex) override;
	// Signal that image list has been cleared
	void listCleared() override;

private:
	void onTimeout();

	// Index of the first image with this path, invalid_index if there is none
	size_t indexByPath(const QString& path) const;

	// Saves the current wallpaper and the next one in order to the settings.
	// Must be called after every change to either, except in listCleared(): listChanged() always follows it.
	void savePosition() const;

	// Requires an up to date _indexById. The current history position stays on its image. If that image is gone,
	// the position moves to the closest earlier one left, or to the first one when there is none.
	void removeObsoleteImagesFromHistory();

private:
	ImageList    _imageList;
	// The image may have been removed from the list since
	qulonglong   _currentWPId;
	// The image to set next when not switching randomly. Equals the list size after the last image.
	size_t       _nextIndexInOrder = 0;
	// Holds exactly the images in the list
	std::map<qulonglong /*id*/, size_t /*index*/> _indexById;
	bool         _bUpdatesEnabled;
	// More than 1 when a deletion is started during another one: moving a file to Trash can process window messages
	int          _numDeletionsInProgress = 0;

// Time
	// List of previously active wallpapers for back/forth navigation
	CHistoryList<qulonglong> _previousWallPapers;
	QTimer                   _qTimer;
	QElapsedTimer            _countdownTimer;
	// The part of the interval that had passed before _countdownTimer was started
	int                      _secondsAlreadyCounted = 0;
	int                      _savedSecondsLeft = 0;

private:
	void startCountdown(int secondsLeft);
};

#endif // WALLPAPERCHANGER_H
