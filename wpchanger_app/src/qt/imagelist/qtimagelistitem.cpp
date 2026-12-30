#include "qtimagelistitem.h"
#include "utils/naturalsorting/cnaturalsorterqcollator.h"

DISABLE_COMPILER_WARNINGS
#include <QDir>
#include <QFileInfo>
RESTORE_COMPILER_WARNINGS

// Number by which a column is sorted. Text columns have none.
static constexpr int SortNumberRole = Qt::UserRole;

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

	const double numPixels = double(img.params()._width) * img.params()._height;
	// Without a size if the list file has none and the image file is missing
	if (numPixels > 0)
	{
		const double bitsPerPixel = img.params()._fileSize * 8.0 / numPixels;
		setText(BppColumn, QString::number(bitsPerPixel, 'f', 2));
		setData(BppColumn, SortNumberRole, bitsPerPixel);
	}

	setText(DimensionsColumn, QString("%1x%2").arg(img.params()._width).arg(img.params()._height));
	setData(DimensionsColumn, SortNumberRole, numPixels);

	setText(FileSizeColumn, QString("%1").arg(img.params()._fileSize / 1024) + " KB");
	setData(FileSizeColumn, SortNumberRole, img.params()._fileSize);

	setDisplayMode(img.stretchMode());

	setText(FolderColumn, img.imageFileFolder());

	setText(ImageFormatColumn, QFileInfo(img.imageFileName()).suffix().toUpper());
}

QVariant QtImageListItem::data(int column, int role) const
{
	if (column == NumberColumn && role == Qt::DisplayRole)
		return QString::number(_number);
	if (column == NumberColumn && role == SortNumberRole)
		return _number;
	return QTreeWidgetItem::data(column, role);
}

void QtImageListItem::setNumber(int number)
{
	// Not setData(): while the rows are sorted by this column, QTreeWidget would copy its list of rows for each changed one, to find its new place.
	// Removing the first image changes the numbers of all others, so the update would take quadratic time.
	_number = number;
}

// Negative, zero or positive as l sorts before, together with or after r
static int compareInColumn(const QTreeWidgetItem& l, const QTreeWidgetItem& r, int column)
{
	const double lNumber = l.data(column, SortNumberRole).toDouble(), rNumber = r.data(column, SortNumberRole).toDouble();
	if (lNumber != rNumber)
		return lNumber < rNumber ? -1 : 1;

	// Also tells apart dimensions with the same number of pixels, such as 1920x1080 and 1080x1920
	return NaturalSort::compare(l.text(column), r.text(column), false);
}

bool QtImageListItem::operator<( const QTreeWidgetItem &other ) const
{
	for (const int column : { treeWidget()->sortColumn(), int(FileNameColumn), int(FolderColumn) })
		if (const int order = compareInColumn(*this, other, column); order != 0)
			return order < 0;
	return false;
}

void QtImageListItem::setCurrent(bool current)
{
	if (data(0, CurrentWallpaperRole).toBool() == current)
		return;

	setData(0, CurrentWallpaperRole, current);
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
