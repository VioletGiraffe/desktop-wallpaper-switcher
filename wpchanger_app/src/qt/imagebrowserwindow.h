#pragma once

#include "wallpaperchanger.h"
#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QMainWindow>
#include <QThreadPool>
RESTORE_COMPILER_WARNINGS

#include <deque>
#include <unordered_map>
#include <vector>

class QImage;
class QListWidgetItem;

namespace Ui {
class ImageBrowserWindow;
}

// Shows a tile for every image of the wallpaper list. The tiles only exist while the window is open.
class ImageBrowserWindow : public QMainWindow, private WallpaperWatcher
{
public:
	// wpChanger must outlive the window
	explicit ImageBrowserWindow(WallpaperChanger& wpChanger, QWidget *parent = nullptr);
	~ImageBrowserWindow() override;

protected:
	void showEvent(QShowEvent *event) override;
	void closeEvent(QCloseEvent *event) override;

private:
	// Removes the tiles of the images that left the list. New images only appear when the window opens.
	void listChanged(size_t index) override;
	void listCleared() override;
	void aboutToDeleteFiles() override;
	void finishedDeletingFiles() override;

	void createTiles();
	void removeAllTiles();

	// Does nothing if the thumbnail has already been requested
	void requestThumbnail(qulonglong imageId);
	// Decodes as many queued thumbnails as there are free threads
	void startQueuedDecodes();
	void onThumbnailDecoded(qulonglong imageId, const QImage& thumbnail);
	// Drops the queued requests and waits for the decodes in progress
	void stopDecoding();

	void showContextMenu(const QPoint& pos);
	// Image double-clicked
	void itemActivated(QListWidgetItem * item);
	//
	void zoomIn();
	void zoomOut();

	std::vector<qulonglong> selectedImageIds() const;

private:
	struct Tile {
		QListWidgetItem* item = nullptr;
		bool thumbnailRequested = false;
	};

	WallpaperChanger       & _wpChanger;
	Ui::ImageBrowserWindow * ui;

	std::unordered_map<qulonglong /*image id*/, Tile> _tiles;

	std::deque<qulonglong /*image id*/> _thumbnailQueue;
	QThreadPool _decodingPool;
	int _numDecodesInProgress = 0; // Includes finished decodes whose results are still to be delivered
	bool _decodingPaused = false;
};
