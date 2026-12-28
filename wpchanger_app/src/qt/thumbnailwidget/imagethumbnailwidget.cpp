#include "imagethumbnailwidget.h"
#include "image.h"
#include "utils/imagescaling.h"
#include "utils/painterutils.h"

DISABLE_COMPILER_WARNINGS
#include <QImage>
#include <QPainter>
#include <QPointF>
#include <QSize>
RESTORE_COMPILER_WARNINGS

ImageThumbnailWidget::ImageThumbnailWidget(QWidget *parent) :
	QWidget(parent)
{
}

bool ImageThumbnailWidget::displayImage(const Image& image)
{
	if (!image.isValidImage())
		return false;

	_image = image.constructQImageObject();
	_scaledImage = {};
	update();
	return true;
}

void ImageThumbnailWidget::paintEvent(QPaintEvent* /*e*/)
{
	if (_image.isNull()) return;

	// In screen pixels, so that painting only copies them
	const qreal pixelRatio = devicePixelRatioF();
	const QSize availableSize(static_cast<int>(width() * pixelRatio), static_cast<int>(height() * pixelRatio));
	const QSize scaledSize = _image.size().scaled(availableSize, Qt::KeepAspectRatio).expandedTo({ 1, 1 });
	if (_scaledImage.size() != scaledSize)
		_scaledImage = scaledImage(_image, scaledSize);
	_scaledImage.setDevicePixelRatio(pixelRatio);

	const QSize margins = availableSize - scaledSize;
	QPainter painter(this);
	painter.drawImage(snappedToDevicePixel(painter, QPointF(margins.width(), margins.height()) / (2 * pixelRatio)), _scaledImage);
}
