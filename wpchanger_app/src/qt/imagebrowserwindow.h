#pragma once

#include "thumbnailloader.h"
#include "wallpaperchanger.h"
#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QMainWindow>
RESTORE_COMPILER_WARNINGS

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
	void listChanged() override;
	void listCleared() override;

	void createTiles();
	void removeAllTiles();

	bool isTileInView(ImageId imageId) const;

	void showContextMenu(const QPoint& pos);
	// Image double-clicked
	void itemActivated(QListWidgetItem * item);
	//
	void zoomIn();
	void zoomOut();

	std::vector<ImageId> selectedImageIds() const;

private:
	WallpaperChanger       & _wpChanger;
	Ui::ImageBrowserWindow * ui;

	std::unordered_map<ImageId, QListWidgetItem*> _tiles;
	ThumbnailLoader _thumbnailLoader;
};
