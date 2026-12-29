#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "compiler/compiler_warnings_control.h"

#include "duplicatefilesearch.h"
#include "duplicateswindow.h"
#include "wallpaperchanger.h"
#include "imagelist/qtimagelistitem.h"
#include "thumbnailwidget/imagethumbnailwidget.h"
#include "imagebrowserwindow.h"

#include "imagelist/cfilterdialog.h"

DISABLE_COMPILER_WARNINGS
#include <QIcon>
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

protected:
	bool event(QEvent* event) override;
	bool eventFilter(QObject* watched, QEvent* event) override;
	void showEvent(QShowEvent* event) override;
	void closeEvent(QCloseEvent* event) override;

private slots:
	// Launch the search UI
	void search();
	// Search the list by given filename pattern
	void searchByFilename(QString name);
	// Select duplicate entries in the list
	void selectDuplicateEntries();
	// Find duplicate files on disk and show them in their own window
	void findDuplicateFiles();
	// Remove non-existent images from list
	void removeNonExistingEntries();
	// Removes current wallpaper from list
	void removeCurrentWp();
	// Moves the file of the current wallpaper to Trash
	void deleteCurrentWp();
	void deleteCurrentAndSwitchToNext();
	// Shows the application log, with a link to the issue tracker
	void reportBug();
	// Request to show "About" window
	void onActionAboutTriggered();
	// Triggers a dialog window to add images to a list
	void onAddImagesTriggered();
	//
	void onImgSelected(QTreeWidgetItem* current, QTreeWidgetItem* prev);

	void onWPDblClick(QModelIndex);

	// Display mode chosen for the selected images
	void displayModeChosen(int comboBoxIndex);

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
	// Quits unless the user cancels the question about unsaved changes
	void exitApp();

// Key pressed
	void keyPressEvent(QKeyEvent* e) override;

// Progress notifications
	void showDuplicateSearchProgress(size_t numFilesCompared, size_t numFiles);


// Slots
	// Image list was updated
	void listChanged() override;
	// Image list was cleared
	void listCleared() override;
	// Current wallpaper changed
	void wallpaperChanged(ImageId id) override;
	// Time until next switch
	void timeToNextSwitch(size_t seconds) override;
	void switchingStateChanged(bool active) override;

private:
	// Replaces the selection: an image that was already selected may be the one to keep when the user deletes the selected ones
	void selectOnly(const std::vector<ImageId>& imageIds);
	// Moves the image's row to the middle of the list, or as near to it as possible. The selection stays.
	void scrollListToImage(ImageId id);

	void dropEvent(QDropEvent*) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;

	//Displays a given message in the status bar
	void setStatusBarMessage(const QString& msg);

	//Remove selected images from the list
	void removeSelectedImages();
	std::vector<ImageId> selectedImageIds() const;

	void displayImageInfo(const Image& image);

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

	void updateWindowTitle();

private:
	Ui::MainWindow              * ui;
	const QIcon                   _switchingTrayIcon;
	const QIcon                   _stoppedTrayIcon;
	QSystemTrayIcon               _trayIcon;
	CFilterDialog                 _imageListFilterDialog;

	ImageBrowserWindow            _browserWindow;
	DuplicatesWindow              _duplicatesWindow;

	WallpaperChanger            & _wpChanger;
	DuplicateFileSearch           _duplicateFileSearch;

	QString                       _currentListFileName;
	QLabel                        _statusBarMsgLabel;
	QLabel                        _statusBarTimeToSwitchLabel;
	QProgressBar                  _progressBar;
	QLabel                        _statusBarNumImages;

	bool                          _offeringToSaveList = false;
	// The user agreed to lose the current changes when the system asked to shut down: the quit that follows must not ask again.
	// Reset when the list changes.
	bool                          _discardConfirmed = false;

	// False while a double click in the list sets the wallpaper
	bool                          _scrollToNewWallpaper = true;
	// The wallpaper changed while the window was hidden
	bool                          _scrollToWallpaperWhenShown = false;

	std::map<ImageId, QtImageListItem*> _imageListWidgetItems;
};

#endif // MAINWINDOW_H
