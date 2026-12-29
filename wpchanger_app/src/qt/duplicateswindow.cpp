#include "duplicateswindow.h"
#include "imagedeletion.h"
#include "imagelist/qtimagelistitem.h"
#include "assert/advanced_assert.h"
#include "qtcore_helpers/displayformatting.hpp"
#include "theme/colorutils.h"
#include "utils/filemanager.h"
#include "widgets/cpersistenceenabler.h"

DISABLE_COMPILER_WARNINGS
#include "ui_duplicateswindow.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QImage>
#include <QList>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterStateGuard>
#include <QPalette>
#include <QPen>
#include <QRegion>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QSize>
#include <QStyle>
#include <QString>
#include <QStyledItemDelegate>
#include <QTreeWidgetItem>
#include <QUrl>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <optional>
#include <utility>

namespace {

enum Column { FileColumn, LocationColumn, DetailColumn }; // Detail: the modification time of a file, or the display mode of a list entry
constexpr int UntickedByUserRole = Qt::UserRole; // bool, of a set

constexpr QSize PreviewSize(160, 90);
constexpr qsizetype PreviewCacheSize = 64 * 1024 * 1024; // More than the sets in view need

class FileItem final : public QTreeWidgetItem
{
public:
	FileItem(QTreeWidgetItem* set, const DuplicateFile& duplicateFile, const QString& detail) :
		QTreeWidgetItem(set),
		file(duplicateFile)
	{
		const QFileInfo info(file.path);
		setText(FileColumn, info.fileName());
		setText(LocationColumn, QDir::toNativeSeparators(info.path()));
		setText(DetailColumn, detail);
		for (const int column : { FileColumn, LocationColumn }) // The columns cut long texts
			setToolTip(column, QDir::toNativeSeparators(file.path));
		setCheckState(FileColumn, Qt::Unchecked);
	}

	DuplicateFile file;
};

// The top-level items are the sets, ticked if the buttons act on them. Their children are the files or list entries, and the one to keep is checked.
FileItem* fileAt(const QTreeWidgetItem* set, int index)
{
	return static_cast<FileItem*>(set->child(index));
}

bool isChecked(const QTreeWidgetItem* item)
{
	return item->checkState(FileColumn) == Qt::Checked;
}

int indexOfFileToKeep(const QTreeWidgetItem* set)
{
	for (int i = 0; i < set->childCount(); ++i)
		if (isChecked(set->child(i)))
			return i;
	return 0;
}

// Requires that the signals of the list are blocked
void keepOnly(QTreeWidgetItem* set, int fileIndex)
{
	for (int i = 0; i < set->childCount(); ++i)
		set->child(i)->setCheckState(FileColumn, i == fileIndex ? Qt::Checked : Qt::Unchecked);
}

ImageId previewImageId(const QTreeWidgetItem* set)
{
	return fileAt(set, 0)->file.imageIds.front();
}

bool isInFolder(const QString& filePath, const QString& folder)
{
#if defined Q_OS_WIN || defined Q_OS_MACOS
	static constexpr Qt::CaseSensitivity caseSensitivity = Qt::CaseInsensitive;
#else
	static constexpr Qt::CaseSensitivity caseSensitivity = Qt::CaseSensitive;
#endif
	QString prefix = QDir(folder).absolutePath();
	if (!prefix.endsWith('/')) // The root folder of a drive does
		prefix += '/';
	return QDir::cleanPath(QFileInfo(filePath).absoluteFilePath()).startsWith(prefix, caseSensitivity);
}

// Adds the preview of a set, and shows the check mark of a file as a radio button
class DuplicatesDelegate final : public QStyledItemDelegate
{
public:
	// preview: see ThumbnailLoader::thumbnailOrRequest()
	DuplicatesDelegate(std::function<std::optional<QImage> (const QModelIndex& set)> preview, QObject* parent) :
		QStyledItemDelegate(parent),
		_preview(std::move(preview))
	{
	}

	QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
	{
		return QStyledItemDelegate::sizeHint(option, index) + QSize(0, isSet(index) ? 12 : 6);
	}

	void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
	{
		QStyleOptionViewItem cell = option;
		initStyleOption(&cell, index);
		const QStyle* style = cell.widget->style();
		const QPainterStateGuard painterStateGuard(painter);

		if (isSet(index))
		{
			style->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);
			painter->setPen(cell.palette.color(cell.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text));
			paintThumbnail(*painter, style->subElementRect(QStyle::SE_ItemViewItemDecoration, &cell, cell.widget), _preview(index));
		}
		else if (index.column() == FileColumn)
		{
			// Everything but the check mark
			const QRect checkMark = style->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &cell, cell.widget);
			style->drawPrimitive(QStyle::PE_PanelItemViewItem, &cell, painter, cell.widget);
			painter->save();
			painter->setClipRegion(QRegion(cell.rect) - checkMark, Qt::IntersectClip);
			style->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);
			painter->restore();
			paintRadioButton(painter, checkMark, cell);
		}
		else
			style->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);
	}

protected:
	void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
	{
		QStyledItemDelegate::initStyleOption(option, index);
		if (isSet(index))
		{
			// Keeps the area for the preview, although there is no icon: QIcon would scale it
			option->features |= QStyleOptionViewItem::HasDecoration;
			option->decorationSize = PreviewSize;
		}
	}

private:
	static bool isSet(const QModelIndex& index) { return !index.parent().isValid(); }

	static void paintRadioButton(QPainter* painter, const QRect& area, const QStyleOptionViewItem& cell)
	{
		const bool checked = cell.checkState == Qt::Checked;
		const QColor accent = cell.palette.color(QPalette::Accent);
		const qreal diameter = std::min(area.width(), area.height()) - 1;
		QRectF circle(0, 0, diameter, diameter);
		circle.moveCenter(QRectF(area).center());

		painter->setRenderHint(QPainter::Antialiasing);
		painter->setPen(QPen(checked ? accent : ColorUtils::mix(cell.palette.color(QPalette::Base), cell.palette.color(QPalette::Text), 0.5f), 1));
		painter->setBrush(cell.palette.color(QPalette::Button));
		painter->drawEllipse(circle);
		if (checked)
		{
			const qreal margin = diameter / 4;
			painter->setPen(Qt::NoPen);
			painter->setBrush(accent);
			painter->drawEllipse(circle.adjusted(margin, margin, -margin, -margin));
		}
	}

private:
	const std::function<std::optional<QImage> (const QModelIndex& set)> _preview;
};

} // namespace

DuplicatesWindow::DuplicatesWindow(WallpaperChanger& wpChanger, QWidget* parent) :
	QDialog(parent),
	_wpChanger(wpChanger),
	ui(new Ui::DuplicatesWindow),
	_thumbnailLoader(wpChanger, [this](ImageId imageId) { return isPreviewInView(imageId); }, PreviewCacheSize)
{
	ui->setupUi(this);
	setWindowFlag(Qt::WindowMaximizeButtonHint);
	enablePersistence(this, "DuplicatesWindow");

	ui->_setList->setAllColumnsShowFocus(false); // The focus frame of a whole row is painted after the delegate, and would tint the preview
	ui->_setList->header()->resizeSection(FileColumn, 320);
	ui->_setList->header()->resizeSection(LocationColumn, 380);
	ui->_setList->setItemDelegate(new DuplicatesDelegate([this](const QModelIndex& set) {
		return _thumbnailLoader.thumbnailOrRequest(previewImageId(ui->_setList->itemFromIndex(set)), PreviewSize, ui->_setList->devicePixelRatioF());
	}, this));
	connect(&_thumbnailLoader, &ThumbnailLoader::thumbnailReady, this, [this](ImageId imageId) {
		if (const QTreeWidgetItem* set = setWithPreviewOf(imageId))
			ui->_setList->viewport()->update(ui->_setList->visualItemRect(set));
	});

	auto* keepRules = new QMenu(this);
	keepRules->addAction("First Added to the List", this, &DuplicatesWindow::keepFirstFiles);
	keepRules->addAction("Oldest", this, &DuplicatesWindow::keepOldestFiles);
	keepRules->addAction("In a Folder...", this, &DuplicatesWindow::keepFilesInFolder);
	ui->_keepRuleButton->setMenu(keepRules);
	ui->_moveToTrashButton->setText("Move to " + trashName());

	connect(ui->_setList, &QTreeWidget::itemChanged, this, &DuplicatesWindow::onItemChanged);
	connect(ui->_setList, &QTreeWidget::itemActivated, this, [](const QTreeWidgetItem* item) {
		if (item->parent())
			QDesktopServices::openUrl(QUrl::fromLocalFile(static_cast<const FileItem*>(item)->file.path));
	});
	connect(ui->_setList, &QTreeWidget::customContextMenuRequested, this, &DuplicatesWindow::showContextMenu);
	connect(ui->_removeFromListButton, &QPushButton::clicked, this, &DuplicatesWindow::removeFromList);
	connect(ui->_moveToTrashButton, &QPushButton::clicked, this, &DuplicatesWindow::moveToTrash);

	_wpChanger.addSubscriber(this);
}

DuplicatesWindow::~DuplicatesWindow()
{
	_wpChanger.removeSubscriber(this);
	delete ui;
}

void DuplicatesWindow::showDuplicateFiles(const std::vector<DuplicateSet>& sets)
{
	showSets(sets, Contents::DuplicateFiles);
}

void DuplicatesWindow::showRepeatedEntries(const std::vector<DuplicateSet>& sets)
{
	showSets(sets, Contents::RepeatedEntries);
}

void DuplicatesWindow::showSets(const std::vector<DuplicateSet>& sets, Contents contents)
{
	_contents = contents;
	const bool files = contents == Contents::DuplicateFiles;
	setWindowTitle(files ? "Duplicate Images" : "Duplicate List Entries");
	ui->_setList->headerItem()->setText(DetailColumn, files ? "Modified" : "Display Mode");
	ui->_keepRuleButton->setVisible(files);
	ui->_moveToTrashButton->setVisible(files); // The entries of a set all have the same file

	{
		const QSignalBlocker noItemSignals(ui->_setList);
		ui->_setList->clear();
		QList<QTreeWidgetItem*> items;
		for (const DuplicateSet& duplicates : sets)
		{
			auto* set = new QTreeWidgetItem;
			for (const DuplicateFile& file : duplicates)
			{
				new FileItem(set, file, files ? QLocale().toString(file.modified, QLocale::ShortFormat)
					: displayModeName(displayModeOnThisSystem(_wpChanger.image(file.imageIds.front()).stretchMode())));
			}
			set->setText(FileColumn, setDescription(set));
			set->setCheckState(FileColumn, Qt::Checked);
			keepOnly(set, 0);
			items.push_back(set);
		}
		ui->_setList->addTopLevelItems(items);
		ui->_setList->expandAll();
		// Not in the loop above: it lays the whole list out if rows were added since the last time
		for (QTreeWidgetItem* set : items)
			set->setFirstColumnSpanned(true);
	}
	updateSummary();

	show();
	raise();
	activateWindow();
}

void DuplicatesWindow::done(int result)
{
	QDialog::done(result);
	removeAllSets();
}

void DuplicatesWindow::removeAllSets()
{
	ui->_setList->clear();
	_thumbnailLoader.clear();
	updateSummary();
}

void DuplicatesWindow::listChanged()
{
	{
		const QSignalBlocker noItemSignals(ui->_setList);
		ui->_setList->setCurrentItem(nullptr); // Each removal of a current row would lay the whole list out, to update the one that follows
		for (int setIndex = ui->_setList->topLevelItemCount() - 1; setIndex >= 0; --setIndex)
		{
			QTreeWidgetItem* set = ui->_setList->topLevelItem(setIndex);
			const int numFiles = set->childCount();
			for (int i = numFiles - 1; i >= 0; --i)
			{
				std::vector<ImageId>& imageIds = fileAt(set, i)->file.imageIds;
				std::erase_if(imageIds, [this](ImageId id) { return !_wpChanger.containsImage(id); });
				if (imageIds.empty())
					delete set->child(i);
			}

			if (set->childCount() < 2)
				delete set;
			else if (set->childCount() != numFiles)
			{
				keepOnly(set, indexOfFileToKeep(set)); // The file to keep may be one of those that left the list
				set->setText(FileColumn, setDescription(set));
			}
		}
	}
	updateSummary();
	if (isVisible())
		QMetaObject::invokeMethod(this, [this] { closeIfEmpty(); }, Qt::QueuedConnection);
}

void DuplicatesWindow::listCleared()
{
	removeAllSets();
	if (isVisible())
		QMetaObject::invokeMethod(this, [this] { closeIfEmpty(); }, Qt::QueuedConnection);
}

void DuplicatesWindow::onItemChanged(QTreeWidgetItem* item)
{
	const QSignalBlocker noItemSignals(ui->_setList);
	if (QTreeWidgetItem* set = item->parent())
		keepOnly(set, set->indexOfChild(item)); // Also if the user has unchecked the file to keep: there always is one
	else
		item->setData(FileColumn, UntickedByUserRole, !isChecked(item));
	updateSummary();
}

void DuplicatesWindow::keepFirstFiles()
{
	chooseFilesToKeep([](const auto& /*files*/) { return 0; });
}

void DuplicatesWindow::keepOldestFiles()
{
	chooseFilesToKeep([](const auto& files) {
		return static_cast<int>(std::ranges::min_element(files, {}, [](const DuplicateFile* file) { return file->modified; }) - files.begin());
	});
}

void DuplicatesWindow::keepFilesInFolder()
{
	const QString folder = QFileDialog::getExistingDirectory(this, "Keep the files in this folder and its subfolders");
	if (!folder.isEmpty())
	{
		chooseFilesToKeep([&folder](const auto& files) {
			const auto file = std::ranges::find_if(files, [&folder](const DuplicateFile* candidate) { return isInFolder(candidate->path, folder); });
			return file != files.end() ? static_cast<int>(file - files.begin()) : -1;
		});
	}
	closeIfEmpty();
}

void DuplicatesWindow::chooseFilesToKeep(const std::function<int(const std::vector<const DuplicateFile*>& files)>& fileToKeep)
{
	{
		const QSignalBlocker noItemSignals(ui->_setList);
		for (int setIndex = 0; setIndex < ui->_setList->topLevelItemCount(); ++setIndex)
		{
			QTreeWidgetItem* set = ui->_setList->topLevelItem(setIndex);
			std::vector<const DuplicateFile*> files;
			for (int i = 0; i < set->childCount(); ++i)
				files.push_back(&fileAt(set, i)->file);

			const int index = fileToKeep(files);
			set->setCheckState(FileColumn, index >= 0 && !set->data(FileColumn, UntickedByUserRole).toBool() ? Qt::Checked : Qt::Unchecked);
			if (index >= 0)
				keepOnly(set, index);
		}
	}
	updateSummary();
}

void DuplicatesWindow::removeExtraCopies(const std::function<void(const std::vector<ImageId>& imageIds)>& remove)
{
	std::vector<ImageId> imageIds, imagesOfChangedFiles;
	for (int setIndex = 0; setIndex < ui->_setList->topLevelItemCount(); ++setIndex)
	{
		const QTreeWidgetItem* set = ui->_setList->topLevelItem(setIndex);
		if (!isChecked(set))
			continue;

		if (_contents == Contents::DuplicateFiles)
		{
			const size_t numChangedBefore = imagesOfChangedFiles.size();
			for (int i = 0; i < set->childCount(); ++i)
				if (const DuplicateFile& file = fileAt(set, i)->file; !isUnchangedSinceSearch(file))
					imagesOfChangedFiles.push_back(file.imageIds.front());
			if (imagesOfChangedFiles.size() > numChangedBefore)
				continue;
		}

		const int fileToKeep = indexOfFileToKeep(set);
		for (int i = 0; i < set->childCount(); ++i)
			if (i != fileToKeep)
				imageIds.insert(imageIds.end(), fileAt(set, i)->file.imageIds.begin(), fileAt(set, i)->file.imageIds.end());
	}

	const QString changedPaths = pathListForMessage(_wpChanger, imagesOfChangedFiles);
	remove(imageIds);

	// Not before: the list and the files can change while the message is open
	if (!changedPaths.isEmpty())
		QMessageBox::warning(this, "Files have changed", "These files have changed since the search or no longer exist. Nothing was removed from their sets:\n\n" + changedPaths);
}

void DuplicatesWindow::removeFromList()
{
	if (_removing)
		return;
	const QScopedValueRollback removing(_removing, true);

	removeExtraCopies([this](const std::vector<ImageId>& imageIds) { _wpChanger.removeImages(imageIds); });
	closeIfEmpty();
}

void DuplicatesWindow::moveToTrash()
{
	assert_and_return_r(_contents == Contents::DuplicateFiles, ); // The extra list entries have the same file as the one to keep
	if (_removing)
		return;
	const QScopedValueRollback removing(_removing, true);

	if (QMessageBox::question(this, "Are you sure?", "Are you sure you want to move the extra copies to the " + trashName() + "? One file of each set is kept.",
		QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes)
		removeExtraCopies([this](const std::vector<ImageId>& imageIds) { moveImagesToTrashInteractive(_wpChanger, imageIds, this); });
	closeIfEmpty();
}

void DuplicatesWindow::closeIfEmpty()
{
	// Not while one of its message boxes is open: this is called again afterwards
	if (ui->_setList->topLevelItemCount() == 0 && QApplication::activeModalWidget() == this)
		close();
}

void DuplicatesWindow::showContextMenu(const QPoint& pos)
{
	const QTreeWidgetItem* item = ui->_setList->itemAt(pos);
	if (!item || !item->parent())
		return;

	const QString path = static_cast<const FileItem*>(item)->file.path;
	QMenu menu;
	menu.addAction("View", this, [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); });
	// NoFollow: the row shows the path of a link, not that of its target
	menu.addAction(revealInFileManagerActionText(), this, [this, path] { revealInFileManagerInteractive(path, this, LinkHandling::NoFollow); });
	menu.exec(ui->_setList->viewport()->mapToGlobal(pos));
	closeIfEmpty(); // The message about a missing file may have been open
}

void DuplicatesWindow::updateSummary()
{
	int numSets = 0, numExtraCopies = 0;
	uint64_t numBytes = 0;
	for (int setIndex = 0; setIndex < ui->_setList->topLevelItemCount(); ++setIndex)
	{
		const QTreeWidgetItem* set = ui->_setList->topLevelItem(setIndex);
		if (!isChecked(set))
			continue;

		++numSets;
		numExtraCopies += set->childCount() - 1;
		numBytes += uint64_t(fileAt(set, 0)->file.size) * uint64_t(set->childCount() - 1);
	}

	QString summary = QString("Sets selected: %1 of %2. ").arg(numSets).arg(ui->_setList->topLevelItemCount());
	if (_contents == Contents::DuplicateFiles)
		summary += QString("Extra copies in them: %1, %2").arg(numExtraCopies).arg(fileSizeToString(numBytes));
	else
		summary += QString("Extra entries in them: %1").arg(numExtraCopies);
	ui->_summaryLabel->setText(summary);
	ui->_removeFromListButton->setEnabled(numSets > 0);
	ui->_moveToTrashButton->setEnabled(numSets > 0);
}

QString DuplicatesWindow::setDescription(const QTreeWidgetItem* set) const
{
	const ImgParams& params = _wpChanger.image(previewImageId(set)).params();
	return QString("%1x%2, %3, %4 %5").arg(params._width).arg(params._height).arg(fileSizeToString(uint64_t(fileAt(set, 0)->file.size)))
		.arg(set->childCount()).arg(_contents == Contents::DuplicateFiles ? "files" : "entries");
}

QTreeWidgetItem* DuplicatesWindow::setWithPreviewOf(ImageId imageId) const
{
	for (int setIndex = 0; setIndex < ui->_setList->topLevelItemCount(); ++setIndex)
		if (QTreeWidgetItem* set = ui->_setList->topLevelItem(setIndex); previewImageId(set) == imageId)
			return set;
	return nullptr;
}

bool DuplicatesWindow::isPreviewInView(ImageId imageId) const
{
	const QTreeWidgetItem* set = setWithPreviewOf(imageId);
	return set && ui->_setList->viewport()->rect().intersects(ui->_setList->visualItemRect(set));
}
