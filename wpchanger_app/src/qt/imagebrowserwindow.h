#pragma once

#include "wallpaperchanger.h"
#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QCache>
#include <QImage>
#include <QMainWindow>
#include <QSize>
#include <QThreadPool>
RESTORE_COMPILER_WARNINGS

#include <deque>
#include <optional>
#include <unordered_map>
#include <vector>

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

	// The area for a thumbnail in a tile, in screen pixels
	QSize thumbnailAreaSize() const;
	// The thumbnail that fits in thumbnailAreaSize(), to be painted without scaling. A null image if the file cannot be decoded.
	// Empty if there is none yet: it is then requested, and its tile is painted again when it is there.
	std::optional<QImage> thumbnailOrRequest(qulonglong imageId);
	// Decodes as many queued thumbnails as there are free threads
	void startQueuedDecodes();
	void onThumbnailDecoded(qulonglong imageId, QSize areaSize, const QImage& thumbnail);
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
		QSize requestedAreaSize; // Of the thumbnail that is queued or being decoded. Not valid if there is none.
	};

	struct Thumbnail {
		QImage image; // Null if the file cannot be decoded
		QSize areaSize; // The thumbnailAreaSize() for which it was decoded
	};

	struct ThumbnailRequest {
		qulonglong imageId;
		QSize areaSize;
	};

	WallpaperChanger       & _wpChanger;
	Ui::ImageBrowserWindow * ui;

	std::unordered_map<qulonglong /*image id*/, Tile> _tiles;

	// The cost is in bytes. The tiles in view are the last to lose their thumbnails, and all of them fit: they have no more pixels than the screen.
	QCache<qulonglong /*image id*/, Thumbnail> _thumbnails{ 512 * 1024 * 1024 };
	// Also holds outdated requests: only the one with the tile's requestedAreaSize is current
	std::deque<ThumbnailRequest> _thumbnailQueue;
	QThreadPool _decodingPool;
	int _numDecodesInProgress = 0; // Includes finished decodes whose results are still to be delivered
	bool _decodingPaused = false;
};
