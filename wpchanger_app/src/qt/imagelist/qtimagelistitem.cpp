#include "qtimagelistitem.h"

DISABLE_COMPILER_WARNINGS
#include <QDir>
#include <QFileInfo>
#include <QVariant>
RESTORE_COMPILER_WARNINGS

static const QString currentWpMarkSymbol = QStringLiteral("▶");

QString displayModeName(WPOPTIONS mode)
{
	switch (mode)
	{
	case CENTERED:
		return "Center";
	case FIT:
		return "Fit";
	case FILL:
		return "Fill";
	case STRETCHED:
		return "Stretch";
	case TILED:
		return "Tile";
	}
	return {};
}

ImageId imageIdOf(const QTreeWidgetItem* row)
{
	return row->data(0, IdRole).value<ImageId>();
}

QtImageListItem::QtImageListItem(ImageId id, const Image& img)
{
	setData(0, IdRole, QVariant::fromValue(id));

	setText(FileNameColumn, img.imageFileName());
	setToolTip(FileNameColumn, QDir::toNativeSeparators(img.imageFilePath())); // The column cuts long names

	// Without a size if the list file has none and the image file is missing
	if (const double numPixels = double(img.params()._width) * img.params()._height; numPixels > 0)
		setText(BppColumn, QString::number(img.params()._fileSize * 8.0 / numPixels, 'f', 2));

	setText(DimensionsColumn, QString("%1x%2").arg(img.params()._width).arg(img.params()._height));
	setData(DimensionsColumn, Qt::UserRole, img.params()._width * img.params()._height);	// This wallpaper's resolution

	setText(FileSizeColumn, QString("%1").arg(img.params()._fileSize / 1024) + " KB");
	setData(FileSizeColumn, Qt::UserRole, img.params()._fileSize / 1024);	// This wallpaper's file size

	setDisplayMode(img.stretchMode());

	setText(FolderColumn, img.imageFileFolder());

	setText(ImageFormatColumn, QFileInfo(img.imageFileName()).suffix().toUpper());
}

bool QtImageListItem::operator<( const QTreeWidgetItem &other ) const
{
	if (treeWidget()->sortColumn() == DimensionsColumn || treeWidget()->sortColumn() == FileSizeColumn)
		return data(treeWidget()->sortColumn(), Qt::UserRole).toUInt() < other.data(treeWidget()->sortColumn(), Qt::UserRole).toUInt();
	else
		return QTreeWidgetItem::operator<(other);
}

void QtImageListItem::setCurrent(bool current)
{
	if (data(0, CurrentWallpaperRole).toBool() == current)
		return;

	setData(0, CurrentWallpaperRole, current);
	setText(MarkerColumn, current ? currentWpMarkSymbol : QString());
	emitDataChanged(); // For all columns: the whole row changes its color
}

void QtImageListItem::setDisplayMode(WPOPTIONS mode)
{
	setText(DisplayModeColumn, displayModeName(displayModeOnThisSystem(mode)));
}

void QtImageListItem::setFileMissing()
{
	setData(0, FileMissingRole, true);
}
