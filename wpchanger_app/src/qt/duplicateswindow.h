#pragma once

#include "duplicatefilesearch.h"
#include "thumbnailloader.h"
#include "wallpaperchanger.h"
#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QDialog>
RESTORE_COMPILER_WARNINGS

#include <functional>
#include <vector>

class QPoint;
class QTreeWidgetItem;

namespace Ui {
class DuplicatesWindow;
}

// Shows sets of duplicate files. The user chooses one file to keep in each set, and removes the others.
class DuplicatesWindow : public QDialog, private WallpaperWatcher
{
public:
	// wpChanger must outlive the window
	explicit DuplicatesWindow(WallpaperChanger& wpChanger, QWidget* parent = nullptr);
	~DuplicatesWindow() override;

	// Opens the window. All images must be in the list.
	void showSets(const std::vector<DuplicateSet>& sets);

	// However the window is closed. The sets only exist while it is open.
	void done(int result) override;

private:
	// Remove the images that left the list
	void listChanged() override;
	void listCleared() override;

	// The user has ticked a set or chosen the file to keep
	void onItemChanged(QTreeWidgetItem* item);
	void keepFirstFiles();
	void keepOldestFiles();
	void keepFilesInFolder();
	// fileToKeep: returns an index in the set, or -1 to untick the set. A set that the user has unticked stays so.
	void chooseFilesToKeep(const std::function<int(const std::vector<const DuplicateFile*>& files)>& fileToKeep);

	// remove: gets the images of all files in the ticked sets except the files to keep. Skips a set if one of its files has changed since the search.
	void removeExtraCopies(const std::function<void(const std::vector<ImageId>& imageIds)>& remove);
	void removeFromList();
	void moveToTrash();
	void removeAllSets();
	void closeIfEmpty();

	void showContextMenu(const QPoint& pos);
	void updateSummary();

	// Null if there is none
	QTreeWidgetItem* setWithPreviewOf(ImageId imageId) const;
	bool isPreviewInView(ImageId imageId) const;

private:
	WallpaperChanger& _wpChanger;
	Ui::DuplicatesWindow* ui;
	bool _removing = false; // Moving files to Trash can process window messages, so another click can arrive meanwhile
	ThumbnailLoader _thumbnailLoader;
};
