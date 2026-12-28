#include "imagelist.h"

DISABLE_COMPILER_WARNINGS
#include <QBuffer>
#include <QByteArray>
#include <QDebug>
#include <QFile>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLatin1StringView>
#include <QSaveFile>
#include <QString>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <iterator>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

struct LoadedList
{
	std::vector<Image> images;
	size_t numDamagedEntries = 0;
};

struct DisplayModeInFile
{
	WPOPTIONS mode;
	QLatin1StringView name;
};

} // namespace

// The first line of a list file is an object with these two values, every other line is an object for one image
static const QString FormatName = QStringLiteral("image list");
static constexpr int FormatVersion = 2;

static constexpr DisplayModeInFile DisplayModesInFile[] = {
	{ CENTERED, "center"_L1 }, { FIT, "fit"_L1 }, { FILL, "fill"_L1 }, { STRETCHED, "stretch"_L1 }, { TILED, "tile"_L1 }
};
static_assert(std::size(DisplayModesInFile) == std::size(AllDisplayModes)); // imageToJson() requires a name for every mode

static QByteArray jsonLine(const QJsonObject& object)
{
	return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

static QJsonObject imageToJson(const Image& image)
{
	const ImgParams& params = image.params();
	return {
		{ "path", image.imageFilePath() },
		{ "width", params._width },
		{ "height", params._height },
		{ "fileSize", params._fileSize },
		{ "mode", std::ranges::find(DisplayModesInFile, params._wpDisplayMode, &DisplayModeInFile::mode)->name }
	};
}

// Requires an object with a path
static Image imageFromJson(const QJsonObject& object)
{
	ImgParams params;
	const QString modeName = object["mode"].toString();
	for (const auto& [mode, name] : DisplayModesInFile)
		if (modeName == name)
			params._wpDisplayMode = mode;

	const QString path = object["path"].toString();
	params._width = object["width"].toInt();
	params._height = object["height"].toInt();
	params._fileSize = object["fileSize"].toInt();
	if (params._width > 0 && params._height > 0 && params._fileSize > 0)
		return Image(path, params);

	Image image(path); // Reads them from the image file
	image.setStretchMode(params._wpDisplayMode);
	return image;
}

static std::optional<LoadedList> loadCurrentVersion(QIODevice& file)
{
	const QJsonObject header = QJsonDocument::fromJson(file.readLine()).object();
	if (header["format"].toString() != FormatName || header["version"].toInt() != FormatVersion)
		return {};

	LoadedList result;
	while (!file.atEnd())
	{
		const QByteArray line = file.readLine().trimmed();
		if (line.isEmpty())
			continue;

		const QJsonObject object = QJsonDocument::fromJson(line).object();
		if (object["path"].toString().isEmpty())
			++result.numDamagedEntries;
		else
			result.images.push_back(imageFromJson(object));
	}
	return result;
}

// Up to version 1.1.0 of the app: binary, with 32-bit little-endian numbers. Starts with the length of the first path.
// An empty file is an empty list.
static std::optional<LoadedList> loadVersion1(QIODevice& file)
{
	// In bytes of UTF-8. The longest path that Windows allows has 32767 UTF-16 characters, each of which takes up to 3 bytes.
	static constexpr int MaxPathLength = 32767 * 3;

	const auto readInt = [&file](int& value) { return file.read(reinterpret_cast<char*>(&value), sizeof(value)) == sizeof(value); };

	LoadedList result;
	while (!file.atEnd())
	{
		int pathLength = 0;
		const bool lengthRead = readInt(pathLength);
		if (lengthRead && (pathLength < 0 || pathLength > MaxPathLength))
			return {};

		const QByteArray path = file.read(pathLength);
		ImgParams params;
		int unusedImageFormat = 0;
		int displayMode = 0;
		if (!lengthRead || path.size() != pathLength
			|| !readInt(params._width) || !readInt(params._height) || !readInt(params._fileSize) || !readInt(unusedImageFormat) || !readInt(displayMode))
		{
			++result.numDamagedEntries; // Cut short
			break;
		}

		if (std::ranges::contains(AllDisplayModes, static_cast<WPOPTIONS>(displayMode)))
			params._wpDisplayMode = static_cast<WPOPTIONS>(displayMode);

		result.images.push_back(Image(QString::fromUtf8(path), params));
	}
	return result;
}

// By the fourth byte: the highest one of a path length, which is always 0 there, or a character of the text.
// The first byte is not enough, because a path length of 123 is '{'.
static bool isVersion1(QIODevice& file)
{
	const QByteArray start = file.peek(4);
	return start.isEmpty() || (start.size() == 4 && start[3] == '\0');
}

ImageList::ImageList()
{
}

size_t ImageList::size() const
{
	return _list.size();
}

void ImageList::addImage(const Image &image)
{
	_list.push_back(image);
	_modified = true;
	invokeCallback(&ImageListWatcher::listChanged, size() - 1);
}

void ImageList::removeImages(const std::vector<size_t> &indexes)
{
	decltype(_list) newList;

	for (size_t i = 0; i < _list.size(); ++i)
	{
		if (std::find(indexes.begin(), indexes.end(), i) == indexes.end())
			newList.push_back(_list[i]);
	}
	if (newList.size() == _list.size())
		return;

	_list = newList;
	_modified = true;

	invokeCallback(&ImageListWatcher::listChanged, invalid_index);
}

const Image &ImageList::operator [](size_t index) const
{
	return _list[index];
}

void ImageList::setStretchMode(size_t index, WPOPTIONS mode)
{
	if (_list[index].stretchMode() == mode)
		return;

	_list[index].setStretchMode(mode);
	_modified = true;
}

bool ImageList::isModified() const
{
	return _modified;
}

bool ImageList::saveList( const QString& filename )
{
	QSaveFile file(filename);
	if (!file.open(QIODevice::WriteOnly))
		return false;

	file.write(jsonLine({ { "format", FormatName }, { "version", FormatVersion } }));
	for (const Image& image : _list)
		file.write(jsonLine(imageToJson(image)));

	// Also fails if any of the writes failed; the old file then stays
	if (!file.commit())
		return false;

	_modified = false;
	return true;
}

std::optional<size_t> ImageList::loadList( const QString& filename )
{
	QFile file(filename);
	if (!file.open(QIODevice::ReadOnly))
		return {};

	QByteArray contents = file.readAll();
	// Not the same as a damaged file: the rest of the list may be readable the next time
	if (file.error() != QFileDevice::NoError)
		return {};

	QBuffer buffer(&contents);
	buffer.open(QIODevice::ReadOnly);
	std::optional<LoadedList> loaded = isVersion1(buffer) ? loadVersion1(buffer) : loadCurrentVersion(buffer);
	if (!loaded || (loaded->images.empty() && loaded->numDamagedEntries > 0))
		return {};

	_modified = loaded->numDamagedEntries > 0;
	_list.clear();
	invokeCallback(&ImageListWatcher::listCleared);
	_list = std::move(loaded->images);
	invokeCallback(&ImageListWatcher::listChanged, invalid_index);
	return loaded->numDamagedEntries;
}

static bool deleteFile(const QString& path, DeletionMode mode)
{
	QFile file(path);
	if (!file.exists())
		return true;

	if (mode == DeletionMode::Permanent)
		file.setPermissions(file.permissions() | QFile::WriteUser);

	const bool deleted = mode == DeletionMode::Trash ? file.moveToTrash() : file.remove();
	if (!deleted)
		qDebug() << "Failed to delete" << path << ":" << file.errorString();
	return deleted;
}

std::vector<qulonglong> ImageList::deleteFilesFromDisk(const std::vector<size_t> &indexes, DeletionMode mode)
{
	std::vector<Image> images;
	for (const size_t index : indexes)
		images.push_back(_list[index]);

	// The list may be changed or saved, and the app may be closed, during this loop: moving a file to Trash can process window messages on Windows
	std::vector<qulonglong> deletedIds;
	for (const Image& image : images)
	{
		if (deleteFile(image.imageFilePath(), mode))
		{
			deletedIds.push_back(image.id());
			_modified = true;
		}
	}

	const size_t numRemoved = std::erase_if(_list, [&deletedIds](const Image& image) { return std::ranges::contains(deletedIds, image.id()); });
	if (numRemoved > 0)
	{
		_modified = true;
		invokeCallback(&ImageListWatcher::listChanged, invalid_index);
	}

	std::vector<qulonglong> failedIds;
	for (const Image& image : _list)
		if (std::ranges::contains(images, image.id(), &Image::id))
			failedIds.push_back(image.id());
	return failedIds;
}
