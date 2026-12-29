#pragma once

#include "wallpaperchanger.h"
#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QCache>
#include <QImage>
#include <QObject>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QThreadPool>
RESTORE_COMPILER_WARNINGS

#include <deque>
#include <functional>
#include <optional>
#include <unordered_map>

class QPainter;

// Paints a result of ThumbnailLoader::thumbnailOrRequest() in the middle of the area: the thumbnail, or a text in the painter's color
// if there is none yet. Returns the place of the thumbnail, which is empty if none was painted.
QRectF paintThumbnail(QPainter& painter, const QRect& area, const std::optional<QImage>& thumbnail);

// Decodes thumbnails of the listed images on background threads, for a view that requests them while it paints.
// No image file is open while files are being deleted.
class ThumbnailLoader : public QObject, private WallpaperWatcher
{
	Q_OBJECT

public:
	// wpChanger must outlive this object.
	// isInView: whether the view shows the image at the moment. The requests for images scrolled out of view are dropped.
	// cacheSizeBytes: the thumbnails in view have to fit
	ThumbnailLoader(WallpaperChanger& wpChanger, std::function<bool(ImageId imageId)> isInView, qsizetype cacheSizeBytes, QObject* parent = nullptr);
	// Waits for the decodes in progress
	~ThumbnailLoader() override;

	// The thumbnail that fits in the area, to be painted without scaling. A null image if the file cannot be decoded.
	// Empty if there is none yet: it is then requested, and thumbnailReady() reports it.
	// Keeps one size per image: a view that shows an image in two sizes at once would make it decode them in turns without end.
	std::optional<QImage> thumbnailOrRequest(ImageId imageId, QSize logicalAreaSize, qreal pixelRatio);
	// Drops all thumbnails and requests, and waits for the decodes in progress
	void clear();

signals:
	// The view has to paint the image again
	void thumbnailReady(ImageId imageId);

private:
	void listChanged() override;
	void listCleared() override;
	void aboutToDeleteFiles() override;
	void finishedDeletingFiles() override;

	// Decodes as many queued thumbnails as there are free threads
	void startQueuedDecodes();
	void onThumbnailDecoded(ImageId imageId, QSize areaSize, const QImage& thumbnail);

private:
	// All area sizes are in screen pixels
	struct Thumbnail {
		QImage image; // Null if the file cannot be decoded
		QSize areaSize; // The area for which it was decoded
	};

	struct ThumbnailRequest {
		ImageId imageId;
		QSize areaSize;
	};

	WallpaperChanger& _wpChanger;
	const std::function<bool(ImageId imageId)> _isInView;

	// The cost is in bytes. The images in view are the last to lose their thumbnails.
	QCache<ImageId, Thumbnail> _thumbnails;
	// Of the thumbnails that are queued or being decoded
	std::unordered_map<ImageId, QSize> _requestedAreaSizes;
	// Also holds outdated requests: only the one with the image's size in _requestedAreaSizes is current
	std::deque<ThumbnailRequest> _thumbnailQueue;
	QThreadPool _decodingPool;
	int _numDecodesInProgress = 0; // Includes finished decodes whose results are still to be delivered
	bool _decodingPaused = false;
};
