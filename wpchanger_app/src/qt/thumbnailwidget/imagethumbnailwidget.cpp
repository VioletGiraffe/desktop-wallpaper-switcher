#include "imagethumbnailwidget.h"
#include "image.h"

DISABLE_COMPILER_WARNINGS
#include <QPainter>
#include <QImage>
#include <QDebug>
RESTORE_COMPILER_WARNINGS

#include <time.h>

ImageThumbnailWidget::ImageThumbnailWidget(QWidget *parent) :
	QWidget(parent)
{
}

bool ImageThumbnailWidget::displayImage(const Image& image)
{
	if (!image.isValidImage())
		return false;

	_imgDrawer = image.constructQImageObject();
	update();
	return true;
}

void ImageThumbnailWidget::paintEvent(QPaintEvent* /*e*/)
{
	if (_imgDrawer.isNull()) return;
	QPainter(this).drawImage(0, 0, _imgDrawer.scaled(width(), height(), Qt::KeepAspectRatio, Qt::SmoothTransformation));

	//	qDebug() << __FUNCTION__ << " " << stop-start << " ms";
}
