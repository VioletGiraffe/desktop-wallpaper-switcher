#include "imagebrowserwindow.h"
#include "imagedeletion.h"

DISABLE_COMPILER_WARNINGS
#include "ui_imagebrowserwindow.h"

#include <QDesktopServices>
#include <QDir>
#include <QIcon>
#include <QImage>
#include <QImageReader>
#include <QListWidgetItem>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QShortcut>
#include <QShowEvent>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QThread>
#include <QUrl>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <functional>
#include <utility>

static const QSize maxThumbSize (300, 300);
static constexpr int ImageIdRole = Qt::UserRole;

namespace {

// Gives all tiles the same size, with or without a thumbnail, and reports the tiles painted without one.
class TileDelegate final : public QStyledItemDelegate
{
public:
	TileDelegate(std::function<void (qulonglong imageId)> onThumbnailMissing, QObject* parent) :
		QStyledItemDelegate(parent),
		_onThumbnailMissing(std::move(onThumbnailMissing))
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
		if (index.data(Qt::DecorationRole).isNull())
			_onThumbnailMissing(index.data(ImageIdRole).toULongLong());

		QStyledItemDelegate::paint(painter, option, index);
	}

protected:
	void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
	{
		const QSize thumbnailArea = option->decorationSize;
		QStyledItemDelegate::initStyleOption(option, index);
		// The base class shrinks the area to the icon, or drops it when there is none
		option->features |= QStyleOptionViewItem::HasDecoration;
		option->decorationSize = thumbnailArea;
	}

private:
	const std::function<void (qulonglong imageId)> _onThumbnailMissing;
};

} // namespace

// Null if the image cannot be decoded
static QImage decodeThumbnail(const QString& path, qreal devicePixelRatio)
{
	QImageReader reader(path);
	// Set before reading: a JPEG is then decoded at a reduced resolution, which is faster
	if (const QSize imageSize = reader.size(); !imageSize.isEmpty())
		reader.setScaledSize(imageSize.scaled(maxThumbSize * devicePixelRatio, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
	QImage thumbnail = reader.read();
	thumbnail.setDevicePixelRatio(devicePixelRatio);
	return thumbnail;
}

ImageBrowserWindow::ImageBrowserWindow(WallpaperChanger& wpChanger, QWidget *parent) :
	QMainWindow(parent),
	_wpChanger(wpChanger),
	ui(new Ui::ImageBrowserWindow)
{
	ui->setupUi(this);
	ui->_thumbnailBrowser->setIconSize(QSize(200,200));
	ui->_thumbnailBrowser->setItemDelegate(new TileDelegate([this](qulonglong imageId) { requestThumbnail(imageId); }, this));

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

	for (size_t i = 0; i < _wpChanger.numImages(); ++i)
	{
		if (!_wpChanger.imageExists(i))
			continue;

		const Image& image = _wpChanger.image(i);
		QListWidgetItem* item = new QListWidgetItem(image.imageFileName() + QString(" (%1x%2)").arg(image.params()._width).arg(image.params()._height));
		item->setData(ImageIdRole, image.id());
		item->setToolTip(QDir::toNativeSeparators(image.imageFilePath()));
		ui->_thumbnailBrowser->addItem(item);
		_tiles[image.id()] = Tile{ .item = item };
	}
}

void ImageBrowserWindow::removeAllTiles()
{
	stopDecoding();
	_tiles.clear();
	ui->_thumbnailBrowser->clear();
}

void ImageBrowserWindow::requestThumbnail(qulonglong imageId)
{
	const auto tile = _tiles.find(imageId);
	if (tile == _tiles.end() || tile->second.thumbnailRequested)
		return;

	tile->second.thumbnailRequested = true;
	_thumbnailQueue.push_back(imageId);
	startQueuedDecodes();
}

void ImageBrowserWindow::startQueuedDecodes()
{
	while (!_decodingPaused && !_thumbnailQueue.empty() && _numDecodesInProgress < _decodingPool.maxThreadCount())
	{
		const qulonglong imageId = _thumbnailQueue.front();
		_thumbnailQueue.pop_front();

		const auto tile = _tiles.find(imageId);
		if (tile == _tiles.end())
			continue;

		if (!ui->_thumbnailBrowser->viewport()->rect().intersects(ui->_thumbnailBrowser->visualItemRect(tile->second.item)))
		{
			// Scrolled out of view: painting the tile again repeats the request
			tile->second.thumbnailRequested = false;
			continue;
		}

		++_numDecodesInProgress;
		const QString path = _wpChanger.image(_wpChanger.indexByID(imageId)).imageFilePath();
		_decodingPool.start([this, imageId, path, devicePixelRatio = devicePixelRatioF()] {
			QImage thumbnail = decodeThumbnail(path, devicePixelRatio);
			QMetaObject::invokeMethod(this, [this, imageId, thumbnail = std::move(thumbnail)] { onThumbnailDecoded(imageId, thumbnail); }, Qt::QueuedConnection);
		});
	}
}

void ImageBrowserWindow::onThumbnailDecoded(qulonglong imageId, const QImage& thumbnail)
{
	--_numDecodesInProgress;

	// The tile may have been removed since the request
	const auto tile = _tiles.find(imageId);
	if (tile != _tiles.end() && !thumbnail.isNull())
		tile->second.item->setIcon(QIcon(QPixmap::fromImage(thumbnail)));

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

void ImageBrowserWindow::listChanged(size_t /*index*/)
{
	std::erase_if(_tiles, [this](const auto& idAndTile) {
		if (_wpChanger.containsImage(idAndTile.first))
			return false;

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
	const std::vector<qulonglong> imageIds = selectedImageIds();
	if (imageIds.empty())
		return;

	const QPoint globalPos = ui->_thumbnailBrowser->viewport()->mapToGlobal(pos);

	QMenu menu;
	QAction * setAsWallpaper = menu.addAction("Set as wallpaper");
	menu.addSeparator();
	QAction * moveToTrash = menu.addAction("Move to Trash");

	QAction * selectedItem = menu.exec(globalPos);
	if (selectedItem == moveToTrash)
	{
		if (QMessageBox::question(this, "Are you sure?", "Are you sure you want to move the selected image(s) to Trash?", QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes)
			moveImagesToTrashInteractive(_wpChanger, imageIds, this);
	}
	else if (selectedItem == setAsWallpaper && _wpChanger.containsImage(imageIds.front()))
		_wpChanger.setWallpaper(_wpChanger.indexByID(imageIds.front()));
}

// Image double-clicked
void ImageBrowserWindow::itemActivated(QListWidgetItem * item)
{
	if (item)
		QDesktopServices::openUrl(QUrl::fromLocalFile(_wpChanger.image(_wpChanger.indexByID(item->data(ImageIdRole).toULongLong())).imageFilePath()));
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

std::vector<qulonglong> ImageBrowserWindow::selectedImageIds() const
{
	std::vector<qulonglong> imageIds;
	for (const QListWidgetItem* item : ui->_thumbnailBrowser->selectedItems())
		imageIds.push_back(item->data(ImageIdRole).toULongLong());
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
