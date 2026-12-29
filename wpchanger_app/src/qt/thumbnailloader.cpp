#include "thumbnailloader.h"
#include "utils/imagescaling.h"
#include "utils/painterutils.h"

DISABLE_COMPILER_WARNINGS
#include <QImageReader>
#include <QMetaObject>
#include <QPainter>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QThread>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <utility>

QRectF paintThumbnail(QPainter& painter, const QRect& area, const std::optional<QImage>& thumbnail)
{
	if (!thumbnail)
	{
		painter.drawText(area, Qt::AlignCenter, "Loading...");
		return {};
	}
	if (thumbnail->isNull())
		return {};

	const QSizeF size = thumbnail->deviceIndependentSize();
	const QPointF topLeft = snappedToDevicePixel(painter, QRectF(area).center() - QPointF(size.width(), size.height()) / 2);
	painter.drawImage(topLeft, *thumbnail);
	return { topLeft, size };
}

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

ThumbnailLoader::ThumbnailLoader(WallpaperChanger& wpChanger, std::function<bool(ImageId imageId)> isInView, qsizetype cacheSizeBytes, QObject* parent) :
	QObject(parent),
	_wpChanger(wpChanger),
	_isInView(std::move(isInView)),
	_thumbnails(cacheSizeBytes)
{
	// One logical processor is left for the UI thread
	_decodingPool.setMaxThreadCount(std::max(QThread::idealThreadCount() - 1, 1));

	_wpChanger.addSubscriber(this);
}

ThumbnailLoader::~ThumbnailLoader()
{
	_wpChanger.removeSubscriber(this);
	_decodingPool.waitForDone(); // The threads use this object
}

std::optional<QImage> ThumbnailLoader::thumbnailOrRequest(ImageId imageId, QSize logicalAreaSize, qreal pixelRatio)
{
	const QSize areaSize = logicalAreaSize * pixelRatio;
	if (Thumbnail* thumbnail = _thumbnails.object(imageId); thumbnail && thumbnail->areaSize == areaSize)
	{
		thumbnail->image.setDevicePixelRatio(pixelRatio);
		return thumbnail->image;
	}

	if (_wpChanger.containsImage(imageId) && _requestedAreaSizes[imageId] != areaSize)
	{
		_requestedAreaSizes[imageId] = areaSize;
		_thumbnailQueue.push_back({ imageId, areaSize });
		startQueuedDecodes();
	}
	return {};
}

void ThumbnailLoader::startQueuedDecodes()
{
	while (!_decodingPaused && !_thumbnailQueue.empty() && _numDecodesInProgress < _decodingPool.maxThreadCount())
	{
		const auto [imageId, areaSize] = _thumbnailQueue.front();
		_thumbnailQueue.pop_front();

		const auto request = _requestedAreaSizes.find(imageId);
		if (request == _requestedAreaSizes.end() || request->second != areaSize)
			continue;

		if (!_isInView(imageId))
		{
			// Scrolled out of view: painting it again repeats the request
			_requestedAreaSizes.erase(imageId);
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

void ThumbnailLoader::onThumbnailDecoded(ImageId imageId, QSize areaSize, const QImage& thumbnail)
{
	--_numDecodesInProgress;

	// Since the request, the image may have left the list, or another size may have been requested
	const auto request = _requestedAreaSizes.find(imageId);
	if (request != _requestedAreaSizes.end() && request->second == areaSize)
	{
		_requestedAreaSizes.erase(request);
		_thumbnails.insert(imageId, new Thumbnail{ thumbnail, areaSize }, thumbnail.sizeInBytes());
		emit thumbnailReady(imageId);
	}

	startQueuedDecodes();
}

void ThumbnailLoader::clear()
{
	_thumbnailQueue.clear();
	_decodingPool.waitForDone();
	_requestedAreaSizes.clear();
	_thumbnails.clear();
}

void ThumbnailLoader::aboutToDeleteFiles()
{
	_decodingPaused = true;
	_decodingPool.waitForDone();
}

void ThumbnailLoader::finishedDeletingFiles()
{
	_decodingPaused = false;
	startQueuedDecodes();
}

void ThumbnailLoader::listChanged()
{
	std::erase_if(_requestedAreaSizes, [this](const auto& idAndSize) { return !_wpChanger.containsImage(idAndSize.first); });
	for (const ImageId imageId : _thumbnails.keys())
		if (!_wpChanger.containsImage(imageId))
			_thumbnails.remove(imageId);
}

void ThumbnailLoader::listCleared()
{
	clear();
}
