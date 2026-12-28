#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "compiler/compiler_warnings_control.h"

#include "wallpaperchanger.h"
#include "imagelist/qtimagelistitem.h"
#include "thumbnailwidget/imagethumbnailwidget.h"
#include "imagebrowserwindow.h"

#include "imagelist/cfilterdialog.h"

DISABLE_COMPILER_WARNINGS
#include <QLabel>
#include <QMainWindow>
#include <QProgressBar>
#include <QSystemTrayIcon>
RESTORE_COMPILER_WARNINGS

#include <vector>
#include <map>

namespace Ui {
	class MainWindow;
}

class MainWindow : public QMainWindow, public WallpaperWatcher
{
	Q_OBJECT

public:
	// wpChanger must outlive the window
	explicit MainWindow(WallpaperChanger& wpChanger, QWidget *parent = nullptr);
	~MainWindow();

	//Deletes all the items of the tree, freeing the memory
	void clearImageList();

	void loadGeometry();

protected:
	virtual bool event(QEvent * event);
	virtual void closeEvent(QCloseEvent * e);

private slots:
	// Launch the search UI
	void search();
	// Search the list by given filename pattern
	void searchByFilename(QString name);
	// Select duplicate entries in the list
	void selectDuplicateEntries();
	// Find and select duplicate files on disk
	void findDuplicateFiles();
	// Remove non-existent images from list
	void removeNonExistingEntries();
	// Removes current wallpaper from list
	void removeCurrentWp();
	// Moves the file of the current wallpaper to Trash
	void deleteCurrentWp();
	void deleteCurrentAndSwitchToNext();
	// Request to show "About" window
	void onActionAboutTriggered();
	// Triggers a dialog window to add images to a list
	void onAddImagesTriggered();
	//
	void onImgSelected(QTreeWidgetItem* current, QTreeWidgetItem* prev);

	void onWPDblClick(QModelIndex);

	// Wallpaper display mode changed
	void displayModeChanged(int mode);

	// Image browser requested
	void openImageBrowser();

	void showImageListContextMenu (const QPoint& pos);

	// Opens settings dialog
	void openSettings();

// Save-load
	// Ctrl+Shift+S. False if the user cancelled or saving failed.
	bool saveImageListAs();
	// Ctrl+S. False if the user cancelled or saving failed.
	bool saveImageList();
	// Ctrl+L
	void loadImageList();

// Switching
	void nextWallpaper();
	void previousWallpaper();
	void stopSwitching();
	void resumeSwitching();

// Interface
	void trayIconActivated(QSystemTrayIcon::ActivationReason reason);
	void restoreWindow();

// Key pressed
	void keyPressEvent(QKeyEvent * e);

// Progress notifications
	void updateProgress(int percent, bool show, QString text);


// Slots
	// Image list was updated
	void listChanged(size_t index) override;
	// Image list was cleared
	void listCleared() override;
	// Current wallpaper changed
	void wallpaperChanged(size_t index) override;
	// Time until next switch
	void timeToNextSwitch(size_t seconds) override;

private:
	void selectImage (qulonglong id);

	void dropEvent(QDropEvent*);
	void dragEnterEvent(QDragEnterEvent *event);

	//Displays a given message in the status bar
	void setStatusBarMessage(const QString& msg);

	//Remove selected images from the list
	void removeSelectedImages();
	//Move the files of the selected images to Trash (and remove the images from the list if successful)
	void moveSelectedImagesToTrash();

	//Displays info for image at specified index
	void displayImageInfo(size_t imageIndex);

	//Updates the contents of image list control according to _wpChanger::_imageList
	void updateImageList(bool totalUpdate);

	void addImagesFromDirecoryRecursively(const QString& dir);

	// Asks whether to save the list if it has unsaved changes. False if the changes would be lost without the user's consent:
	// the caller must then keep the list.
	[[nodiscard]] bool offerToSaveList();
	void openImageList(const QString& filename);
	// False if saving failed
	bool saveImageListTo(const QString& filename);
	void setCurrentListFile(const QString& filename);

	void saveGeometryToSettings();

	void updateWindowTitle();

signals:
	// To update UI from within worker threads
	void signalUpdateProgress(int percent, bool show, QString text);


private:
	Ui::MainWindow              * ui;
	QSystemTrayIcon               _trayIcon;
	CFilterDialog                 _imageListFilterDialog;

	ImageBrowserWindow            _browserWindow;

	std::vector<QtImageListItem>  _itemsList;
	WallpaperChanger            & _wpChanger;

	QString                       _currentListFileName;
	QLabel                        _statusBarMsgLabel;
	QLabel                        _statusBarTimeToSwitchLabel;
	QProgressBar                  _progressBar;
	QLabel                        _statusBarNumImages;

	size_t                        _timeToSwitch;

	bool                          _shownBefore = false;
	bool                          _offeringToSaveList = false;
	// The user chose to lose the current changes when the system asked to shut down. Reset when the list changes again.
	bool                          _discardConfirmed = false;

	std::map<qulonglong /*id*/, QtImageListItem* /*item*/> _imageListWidgetItems;
};

#endif // MAINWINDOW_H
