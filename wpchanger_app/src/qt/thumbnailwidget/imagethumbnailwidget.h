#ifndef IMAGETHUMBNAILWIDGET_H
#define IMAGETHUMBNAILWIDGET_H

#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QImage>
#include <QWidget>
RESTORE_COMPILER_WARNINGS

class Image;

class ImageThumbnailWidget : public QWidget
{
public:
	explicit ImageThumbnailWidget(QWidget *parent = 0);

	bool displayImage (const Image& image);

protected:
	void paintEvent  (QPaintEvent* e) override;

private:
	//The image for which to draw a thumbnail
	QImage _image;
	// _image at its size on the screen. Null until painted.
	QImage _scaledImage;
};

#endif // IMAGETHUMBNAILWIDGET_H
