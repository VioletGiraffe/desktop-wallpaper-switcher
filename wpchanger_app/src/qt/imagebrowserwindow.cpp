#include "imagebrowserwindow.h"
#include "imagedeletion.h"
#include "utils/filemanager.h"
#include "utils/imagescaling.h"
#include "utils/painterutils.h"

DISABLE_COMPILER_WARNINGS
#include "ui_imagebrowserwindow.h"

#include <QDesktopServices>
#include <QDir>
#include <QImage>
#include <QImageReader>
#include <QListWidgetItem>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterStateGuard>
#include <QPalette>
#include <QPen>
#include <QShortcut>
#include <QShowEvent>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QThread>
#include <QUrl>
#include <QVariant>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

static const QSize maxThumbSize (300, 300);
static constexpr int ImageIdRole = Qt::UserRole;

namespace {

// Gives all tiles the same size, with or without a thumbnail, and paints the thumbnails without scaling them.
// The items have no icons: QIcon rounds sizes to logical pixels, and scales an image that does not match.
class TileDelegate final : public QStyledItemDelegate
{
public:
	// thumbnail: see ImageBrowserWindow::thumbnailOrRequest()
	TileDelegate(std::function<std::optional<QImage> (ImageId imageId)> thumbnail, QObject* parent) :
		QStyledItemDelegate(parent),
		_thumbnail(std::move(thumbnail))
	{
	}

	QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& /*index*/) const override
	{
		static constexpr int TextLines = 2;
		const int margins = 2 * (option.widget->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, &option, option.widget) + 1);
		return option.decorationSize + QSize(margins, margins + TextLines * option.fontMetrics.lineSpacing());
	}

	void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
	{
		QStyleOptionViewItem tileOption = option;
		initStyleOption(&tileOption, index);
		// Keeps the area for the thumbnail, although there is no icon
		tileOption.features |= QStyleOptionViewItem::HasDecoration;

		const bool selected = tileOption.state & QStyle::State_Selected;
		if (selected)
		{
			paintSelection(painter, tileOption);
			tileOption.palette.setColor(QPalette::Text, tileOption.palette.color(QPalette::HighlightedText));
		}
		// The style only adds the text
		tileOption.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver);

		const QStyle* style = option.widget->style();
		style->drawControl(QStyle::CE_ItemViewItem, &tileOption, painter, option.widget);
		const QRect area = style->subElementRect(QStyle::SE_ItemViewItemDecoration, &tileOption, option.widget);

		const QPainterStateGuard painterStateGuard(painter);
		const std::optional<QImage> thumbnail = _thumbnail(index.data(ImageIdRole).value<ImageId>());
		if (!thumbnail)
		{
			painter->setPen(tileOption.palette.color(QPalette::Text));
			painter->drawText(area, Qt::AlignCenter, "Loading...");
		}
		else if (!thumbnail->isNull())
		{
			const QSizeF size = thumbnail->deviceIndependentSize();
			const QPointF topLeft = snappedToDevicePixel(*painter, QRectF(area).center() - QPointF(size.width(), size.height()) / 2);
			painter->drawImage(topLeft, *thumbnail);

			if (selected)
			{
				painter->setOpacity(0.3);
				painter->fillRect(QRectF(topLeft, size), option.palette.color(QPalette::Accent));
			}
		}
	}

private:
	static void paintSelection(QPainter* painter, const QStyleOptionViewItem& tile)
	{
		const QPainterStateGuard painterStateGuard(painter);
		painter->setRenderHint(QPainter::Antialiasing);
		painter->setPen(QPen(tile.palette.color(QPalette::Accent), 2));
		painter->setBrush(tile.palette.color(QPalette::Highlight));
		painter->drawRoundedRect(QRectF(tile.rect).adjusted(1, 1, -1, -1), 6, 6);
	}

private:
	const std::function<std::optional<QImage> (ImageId imageId)> _thumbnail;
};

} // namespace

// The image scaled to fit in areaSize. Null if it cannot be decoded.
static QImage decodeThumbnail(const QString& path, QSize areaSize)
{
	const auto fittedSize = [areaSize](QSize imageSize) { return imageSize.scaled(areaSize, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)); };

	QImageReader reader(path);
	// Set before reading: a JPEG is then decoded at a reduced resolution, which is faster
	if (const QSize imageSize = reader.size(); !imageSize.isEmpty())
		reader.setScaledSize(fittedSize(imageSize));
	QImage thumbnail = reader.read();
	if (thumbnail.isNull())
		return {};

	// Only for images whose size is not known before reading
	thumbnail = scaledImage(thumbnail, fittedSize(thumbnail.size()));
	// The formats that are painted without a conversion
	thumbnail.convertTo(thumbnail.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
	return thumbnail;
}

ImageBrowserWindow::ImageBrowserWindow(WallpaperChanger& wpChanger, QWidget *parent) :
	QMainWindow(parent),
	_wpChanger(wpChanger),
	ui(new Ui::ImageBrowserWindow)
{
	ui->setupUi(this);
	ui->_thumbnailBrowser->setIconSize(QSize(200,200));
	ui->_thumbnailBrowser->setItemDelegate(new TileDelegate([this](ImageId imageId) { return thumbnailOrRequest(imageId); }, this));

	// One logical processor is left for the UI thread
	_decodingPool.setMaxThreadCount(std::max(QThread::idealThreadCount() - 1, 1));

	QShortcut* zoomInShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Plus), this);
	connect(zoomInShortcut, &QShortcut::activated, this, &ImageBrowserWindow::zoomIn);

	QShortcut* zoomOutShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Minus), this);
	connect(zoomOutShortcut, &QShortcut::activated, this, &ImageBrowserWindow::zoomOut);

	connect(ui->_thumbnailBrowser, &QListWidget::customContextMenuRequested, this, &ImageBrowserWindow::showContextMenu);
	connect(ui->_thumbnailBrowser, &QListWidget::itemActivated, this, &ImageBrowserWindow::itemActivated);

	_wpChanger.addSubscriber(this);
}

ImageBrowserWindow::~ImageBrowserWindow()
{
	_wpChanger.removeSubscriber(this);
	stopDecoding();
	delete ui;
}

void ImageBrowserWindow::createTiles()
{
	removeAllTiles();

	for (const auto& [id, image] : _wpChanger.images())
	{
		if (!_wpChanger.imageExists(id))
			continue;

		QListWidgetItem* item = new QListWidgetItem(image.imageFileName() + QString(" (%1x%2)").arg(image.params()._width).arg(image.params()._height));
		item->setData(ImageIdRole, QVariant::fromValue(id));
		item->setToolTip(QDir::toNativeSeparators(image.imageFilePath()));
		ui->_thumbnailBrowser->addItem(item);
		_tiles[id] = Tile{ .item = item };
	}
}

void ImageBrowserWindow::removeAllTiles()
{
	stopDecoding();
	_tiles.clear();
	_thumbnails.clear();
	ui->_thumbnailBrowser->clear();
}

QSize ImageBrowserWindow::thumbnailAreaSize() const
{
	return ui->_thumbnailBrowser->iconSize() * ui->_thumbnailBrowser->devicePixelRatioF();
}

std::optional<QImage> ImageBrowserWindow::thumbnailOrRequest(ImageId imageId)
{
	const QSize areaSize = thumbnailAreaSize();
	if (Thumbnail* thumbnail = _thumbnails.object(imageId); thumbnail && thumbnail->areaSize == areaSize)
	{
		thumbnail->image.setDevicePixelRatio(ui->_thumbnailBrowser->devicePixelRatioF());
		return thumbnail->image;
	}

	if (const auto tile = _tiles.find(imageId); tile != _tiles.end() && tile->second.requestedAreaSize != areaSize)
	{
		tile->second.requestedAreaSize = areaSize;
		_thumbnailQueue.push_back({ imageId, areaSize });
		startQueuedDecodes();
	}
	return {};
}

void ImageBrowserWindow::startQueuedDecodes()
{
	while (!_decodingPaused && !_thumbnailQueue.empty() && _numDecodesInProgress < _decodingPool.maxThreadCount())
	{
		const auto [imageId, areaSize] = _thumbnailQueue.front();
		_thumbnailQueue.pop_front();

		const auto tile = _tiles.find(imageId);
		if (tile == _tiles.end() || tile->second.requestedAreaSize != areaSize)
			continue;

		if (!ui->_thumbnailBrowser->viewport()->rect().intersects(ui->_thumbnailBrowser->visualItemRect(tile->second.item)))
		{
			// Scrolled out of view: painting the tile again repeats the request
			tile->second.requestedAreaSize = {};
			continue;
		}

		++_numDecodesInProgress;
		const QString path = _wpChanger.image(imageId).imageFilePath();
		_decodingPool.start([this, imageId, areaSize, path] {
			QImage thumbnail = decodeThumbnail(path, areaSize);
			QMetaObject::invokeMethod(this, [this, imageId, areaSize, thumbnail = std::move(thumbnail)] { onThumbnailDecoded(imageId, areaSize, thumbnail); }, Qt::QueuedConnection);
		});
	}
}

void ImageBrowserWindow::onThumbnailDecoded(ImageId imageId, QSize areaSize, const QImage& thumbnail)
{
	--_numDecodesInProgress;

	// Since the request, the tile may have been removed, or may have requested another size
	const auto tile = _tiles.find(imageId);
	if (tile != _tiles.end() && tile->second.requestedAreaSize == areaSize)
	{
		tile->second.requestedAreaSize = {};
		_thumbnails.insert(imageId, new Thumbnail{ thumbnail, areaSize }, thumbnail.sizeInBytes());
		ui->_thumbnailBrowser->viewport()->update(ui->_thumbnailBrowser->visualItemRect(tile->second.item));
	}

	startQueuedDecodes();
}

void ImageBrowserWindow::stopDecoding()
{
	_thumbnailQueue.clear();
	_decodingPool.waitForDone();
}

void ImageBrowserWindow::aboutToDeleteFiles()
{
	_decodingPaused = true;
	_decodingPool.waitForDone();
}

void ImageBrowserWindow::finishedDeletingFiles()
{
	_decodingPaused = false;
	startQueuedDecodes();
}

void ImageBrowserWindow::listChanged()
{
	std::erase_if(_tiles, [this](const auto& idAndTile) {
		if (_wpChanger.containsImage(idAndTile.first))
			return false;

		_thumbnails.remove(idAndTile.first);
		delete idAndTile.second.item; // Also removes it from the widget
		return true;
	});
}

void ImageBrowserWindow::listCleared()
{
	removeAllTiles();
}

void ImageBrowserWindow::showContextMenu(const QPoint &pos)
{
	// Before the menu and the question open: the list and the selection can change while they are open
	const std::vector<ImageId> imageIds = selectedImageIds();
	if (imageIds.empty())
		return;

	const QListWidgetItem* currentItem = ui->_thumbnailBrowser->currentItem();
	const ImageId clickedImageId = currentItem && currentItem->isSelected() ? currentItem->data(ImageIdRole).value<ImageId>() : imageIds.front();
	const QPoint globalPos = ui->_thumbnailBrowser->viewport()->mapToGlobal(pos);

	QMenu menu;
	QAction * setAsWallpaper = menu.addAction("Set as Wallpaper");
	QAction * openInFileManager = menu.addAction(revealInFileManagerActionText());
	menu.addSeparator();
	QAction * moveToTrash = menu.addAction("Move to Trash");

	QAction * selectedItem = menu.exec(globalPos);
	if (selectedItem == moveToTrash)
	{
		if (QMessageBox::question(this, "Are you sure?", "Are you sure you want to move the selected image(s) to Trash?", QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes)
			moveImagesToTrashInteractive(_wpChanger, imageIds, this);
	}
	else if (selectedItem == setAsWallpaper)
	{
		if (_wpChanger.containsImage(clickedImageId))
			_wpChanger.setWallpaper(clickedImageId);
	}
	else if (selectedItem == openInFileManager)
	{
		if (_wpChanger.containsImage(clickedImageId))
		{
			const Image& image = _wpChanger.image(clickedImageId);
			// NoFollow: a tile shows the path of a link, not that of its target
			if (!revealInFileManager(image.imageFilePath(), LinkHandling::NoFollow) && !openFolderInFileManager(image.imageFileFolder()))
				QMessageBox::warning(this, "Folder not found", "This folder was not found:\n\n" + QDir::toNativeSeparators(image.imageFileFolder()));
		}
	}
}

// Image double-clicked
void ImageBrowserWindow::itemActivated(QListWidgetItem * item)
{
	if (item)
		QDesktopServices::openUrl(QUrl::fromLocalFile(_wpChanger.image(item->data(ImageIdRole).value<ImageId>()).imageFilePath()));
}

void ImageBrowserWindow::zoomIn()
{
	const QSize newSize = ui->_thumbnailBrowser->iconSize() + QSize(50, 50);
	if (newSize.width() <= maxThumbSize.width() && newSize.height() <= maxThumbSize.height())
		ui->_thumbnailBrowser->setIconSize(newSize);
}

void ImageBrowserWindow::zoomOut()
{
	const QSize newSize = ui->_thumbnailBrowser->iconSize() - QSize(50, 50);
	if (newSize.width() > 0 && newSize.height() > 0)
		ui->_thumbnailBrowser->setIconSize(newSize);
}

std::vector<ImageId> ImageBrowserWindow::selectedImageIds() const
{
	std::vector<ImageId> imageIds;
	for (const QListWidgetItem* item : ui->_thumbnailBrowser->selectedItems())
		imageIds.push_back(item->data(ImageIdRole).value<ImageId>());
	return imageIds;
}

void ImageBrowserWindow::showEvent(QShowEvent *event)
{
	QMainWindow::showEvent(event);

	// Spontaneous: the window was restored from the minimized state, its tiles are still there
	if (event->spontaneous())
		return;

	createTiles();
	raise();
	activateWindow();
}

void ImageBrowserWindow::closeEvent(QCloseEvent *event)
{
	QMainWindow::closeEvent(event);

	removeAllTiles();
}
