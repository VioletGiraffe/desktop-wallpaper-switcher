#ifndef IMAGE_H
#define IMAGE_H

#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QImage>
#include <QString>
RESTORE_COMPILER_WARNINGS

class QWidget;

// Not used: only stored in list files, as a part of ImgParams
enum IMGFORMAT {JPG, BMP, PNG, GIF, TIFF, XBM, XPM, UNKN};
// How the image is placed on the screen. The values are stored in list files. 2 was used by old versions.
enum WPOPTIONS : int {
	CENTERED = 0,
	FIT = 1, // The whole image is visible, with bars if its proportions differ from the screen's
	FILL = 3, // Covers the whole screen, cropped if its proportions differ from the screen's
	STRETCHED = 4, // Covers the whole screen, distorted if its proportions differ from the screen's
	TILED = 5
};
// In the order in which the user sees them
inline constexpr WPOPTIONS AllDisplayModes[] = { CENTERED, FIT, FILL, STRETCHED, TILED };

struct ImgParams
{
	ImgParams () : _width (0), _height(0), _fileSize(0), _fmt(UNKN), _wpDisplayMode(FIT) {}
	bool operator== (const ImgParams& other) const { return _width == other._width && _height == other._height && _fileSize == other._fileSize && _fmt == other._fmt && _wpDisplayMode == other._wpDisplayMode; }
	bool operator!= (const ImgParams& other) const { return !operator==(other); }
	int _width, _height;
	int _fileSize;
	IMGFORMAT _fmt;
	WPOPTIONS _wpDisplayMode;
} ;

//Class for Image object
class Image
{
public:
	Image();

	//Creates Image object for the specified image file
	Image(const QString& filename, ImgParams params = ImgParams());

	bool isValidImage () const;

	//Associates this object with another image file. Returns whether the file is a valid image or not
	bool loadFromFile(const QString& filename);

	//
	const QString& imageFilePath () const;
	const QString& imageFileFolder () const;
	const QString& imageFileName () const;
	QImage constructQImageObject () const;
	const ImgParams& params() const;

	//
	WPOPTIONS stretchMode () const;
	void setStretchMode (WPOPTIONS mode);

	qulonglong id() const;

	// Careful, expensive operation. 0 if the file cannot be read.
	qulonglong contentsHash() const;

private:
	//The name of file this Image object is associated with
	QString _filePath;
	QString _name;
	QString _folder;

	qulonglong _id;

	//Is this Image object associated with a valid file?
	bool _isValid;

	//Properties of the image
	ImgParams _params;

};

#endif // IMAGE_H
