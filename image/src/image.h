#ifndef IMAGE_H
#define IMAGE_H

#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QImage>
#include <QString>
RESTORE_COMPILER_WARNINGS

class QWidget;

// How the image is placed on the screen. List files of version 1 contain these values, and 2, which has no meaning any more.
enum WPOPTIONS : int {
	CENTERED = 0,
	FIT = 1, // The whole image is visible, with bars if its proportions differ from the screen's
	FILL = 3, // Covers the whole screen, cropped if its proportions differ from the screen's
	STRETCHED = 4, // Covers the whole screen, distorted if its proportions differ from the screen's
	TILED = 5
};
// In the order in which the user sees them
inline constexpr WPOPTIONS AllDisplayModes[] = { CENTERED, FIT, FILL, STRETCHED, TILED };

// The mode that is shown and used in place of the given one. The same mode, unless the system does not have it.
constexpr WPOPTIONS displayModeOnThisSystem(WPOPTIONS mode)
{
#ifdef __APPLE__
	return mode == TILED ? CENTERED : mode;
#else
	return mode;
#endif
}

struct ImgParams
{
	bool operator== (const ImgParams& other) const = default;

	int _width = 0;
	int _height = 0;
	int _fileSize = 0;
	WPOPTIONS _wpDisplayMode = FIT;
};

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

	// Careful, expensive operation. 0 if the file cannot be read.
	qulonglong contentsHash() const;

private:
	//The name of file this Image object is associated with
	QString _filePath;
	QString _name;
	QString _folder;

	//Is this Image object associated with a valid file?
	bool _isValid;

	//Properties of the image
	ImgParams _params;

};

#endif // IMAGE_H
