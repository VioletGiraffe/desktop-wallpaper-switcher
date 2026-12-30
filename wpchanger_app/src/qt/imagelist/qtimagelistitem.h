#ifndef IMAGELISTITEM_H
#define IMAGELISTITEM_H

#include "compiler/compiler_warnings_control.h"
#include "imagelist.h"

DISABLE_COMPILER_WARNINGS
#include <QString>
#include <QTreeWidgetItem>
RESTORE_COMPILER_WARNINGS

// Data of a whole row, stored in column 0
enum {
	IdRole = Qt::UserRole + 1, // ImageId
	CurrentWallpaperRole, // bool
	FileMissingRole // bool
};

// Columns
enum {
	MarkerColumn,
	FileNameColumn,
	BppColumn,
	DimensionsColumn,
	FileSizeColumn,
	DisplayModeColumn,
	ImageFormatColumn,
	FolderColumn
};

QString displayModeName(WPOPTIONS mode);
// Requires a row of the image list
ImageId imageIdOf(const QTreeWidgetItem* row);

class QtImageListItem : public QTreeWidgetItem
{
public:
	QtImageListItem(ImageId id, const Image& img);

	// Orders by the sorted column, then by name, then by folder. The current wallpaper comes first in MarkerColumn.
	bool operator<(const QTreeWidgetItem &other) const override;

	void setCurrent(bool current);
	void setDisplayMode(WPOPTIONS mode);
	void setFileMissing();
};

#endif // IMAGELISTITEM_H
