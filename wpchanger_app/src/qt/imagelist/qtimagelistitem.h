#ifndef IMAGELISTITEM_H
#define IMAGELISTITEM_H

#include "compiler/compiler_warnings_control.h"
#include "imagelist.h"

DISABLE_COMPILER_WARNINGS
#include <QString>
#include <QTreeWidgetItem>
#include <QVariant>
RESTORE_COMPILER_WARNINGS

// Data of a whole row, stored in column 0
enum {
	IdRole = Qt::UserRole + 1, // ImageId
	CurrentWallpaperRole, // bool
	FileMissingRole // bool
};

// Columns
enum {
	NumberColumn, // The image's place in the order for switching, from 1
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

	QVariant data(int column, int role) const override;
	// Orders by the sorted column, then by name, then by folder.
	bool operator<(const QTreeWidgetItem &other) const override;

	// Does not repaint the row
	void setNumber(int number);
	void setCurrent(bool current);
	void setDisplayMode(WPOPTIONS mode);
	void setFileMissing();

private:
	int _number = 0;
};

#endif // IMAGELISTITEM_H
