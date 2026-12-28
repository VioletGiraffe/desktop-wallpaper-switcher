#ifndef IMAGELISTITEM_H
#define IMAGELISTITEM_H

#include "compiler/compiler_warnings_control.h"
#include "image.h"

DISABLE_COMPILER_WARNINGS
#include <QString>
#include <QTreeWidgetItem>
RESTORE_COMPILER_WARNINGS

// Data of a whole row, stored in column 0
enum {
	IdRole = Qt::UserRole + 1,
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

class QtImageListItem : public QTreeWidgetItem
{
public:
	QtImageListItem(const Image& img, bool currentlySetWallpaper = false);

	virtual bool operator<(const QTreeWidgetItem &other) const;

	void setCurrent(bool current = true);
	void setDisplayMode(WPOPTIONS mode);
	void setFileMissing();
};

#endif // IMAGELISTITEM_H
