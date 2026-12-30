#include "imagelist.h"
#include "assert/advanced_assert.h"

DISABLE_COMPILER_WARNINGS
#include <QBuffer>
#include <QByteArray>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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

// Ends with a slash, also if it is the root of a drive
static QString folderOfListFile(const QString& listFilePath)
{
	const QString folder = QFileInfo(listFilePath).absolutePath();
	return folder.endsWith('/') ? folder : folder + '/';
}

// Relative to the list's folder if the image is there or below, so that the folder can be moved together with its images
static QString pathInFile(const QString& imagePath, const QString& listFolder)
{
	// Not QDir::relativeFilePath(): on Windows, for a list in D:/ it turns /Users/me/a.jpg, a path from a Mac, into Users/me/a.jpg
	const QString cleanImagePath = QDir::cleanPath(imagePath);
	return cleanImagePath.startsWith(listFolder, PathCaseSensitivity) ? cleanImagePath.sliced(listFolder.size()) : imagePath;
}

static QString pathFromFile(const QString& path, const QString& listFolder)
{
	// A list may come from another system, and Qt recognizes drive letters only on Windows.
	// With the slash: on macOS "a:b.jpg" is the file that Finder shows as "a/b.jpg".
	const bool hasDriveLetter = path.size() > 2 && path[0].isLetter() && path[1] == ':' && path[2] == '/';
	return !hasDriveLetter && QDir::isRelativePath(path) ? QDir::cleanPath(listFolder + path) : path;
}

static QJsonObject imageToJson(const Image& image, const QString& listFolder)
{
	const ImgParams& params = image.params();
	return {
		{ "path", pathInFile(image.imageFilePath(), listFolder) },
		{ "width", params._width },
		{ "height", params._height },
		{ "fileSize", params._fileSize },
		{ "mode", std::ranges::find(DisplayModesInFile, params._wpDisplayMode, &DisplayModeInFile::mode)->name }
	};
}

// Requires an object with a path
static Image imageFromJson(const QJsonObject& object, const QString& listFolder)
{
	ImgParams params;
	const QString modeName = object["mode"].toString();
	for (const auto& [mode, name] : DisplayModesInFile)
		if (modeName == name)
			params._wpDisplayMode = mode;

	const QString path = pathFromFile(object["path"].toString(), listFolder);
	params._width = object["width"].toInt();
	params._height = object["height"].toInt();
	params._fileSize = object["fileSize"].toInt();
	if (params._width > 0 && params._height > 0 && params._fileSize > 0)
		return Image(path, params);

	Image image(path); // Reads them from the image file
	image.setStretchMode(params._wpDisplayMode);
	return image;
}

static std::optional<LoadedList> loadCurrentVersion(QIODevice& file, const QString& listFolder)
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
			result.images.push_back(imageFromJson(object, listFolder));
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

const chunked_deque<ListedImage>& ImageList::images() const
{
	return _images;
}

const Image* ImageList::find(ImageId id) const
{
	const auto position = _positionById.find(id);
	return position != _positionById.end() ? &position->second->image : nullptr;
}

std::optional<ImageId> ImageList::following(ImageId id) const
{
	const auto position = _positionById.find(id);
	assert_and_return_r(position != _positionById.end(), {});

	const auto next = std::next(position->second);
	return next != _images.end() ? std::optional(next->id) : std::nullopt;
}

ImageId ImageList::append(const Image& image)
{
	const ImageId id{ ++_lastId };
	_images.push_back({ id, image });
	_positionById.emplace(id, std::prev(_images.end()));
	return id;
}

void ImageList::addImage(const Image &image)
{
	const ImageId id = append(image);
	_modified = true;
	invokeCallback(&ImageListWatcher::imageAdded, id);
}

void ImageList::removeImages(const std::vector<ImageId>& ids)
{
	const size_t previousSize = _images.size();
	for (const ImageId id : ids)
	{
		const auto position = _positionById.find(id);
		if (position == _positionById.end())
			continue;

		invokeCallback(&ImageListWatcher::imageAboutToBeRemoved, id);
		_images.erase(position->second);
		_positionById.erase(position);
	}
	if (_images.size() == previousSize)
		return;

	_modified = true;
	invokeCallback(&ImageListWatcher::listChanged);
}

void ImageList::setStretchMode(ImageId id, WPOPTIONS mode)
{
	const auto position = _positionById.find(id);
	assert_and_return_r(position != _positionById.end(), );

	Image& image = position->second->image;
	if (image.stretchMode() == mode)
		return;

	image.setStretchMode(mode);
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
	const QString listFolder = folderOfListFile(filename);
	for (const auto& [id, image] : _images)
		file.write(jsonLine(imageToJson(image, listFolder)));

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
	std::optional<LoadedList> loaded = isVersion1(buffer) ? loadVersion1(buffer) : loadCurrentVersion(buffer, folderOfListFile(filename));
	if (!loaded || (loaded->images.empty() && loaded->numDamagedEntries > 0))
		return {};

	_modified = loaded->numDamagedEntries > 0;
	_positionById.clear();
	_images.clear();
	invokeCallback(&ImageListWatcher::listCleared);
	for (const Image& image : loaded->images)
		append(image);
	invokeCallback(&ImageListWatcher::listChanged);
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

std::vector<ImageId> ImageList::deleteFilesFromDisk(const std::vector<ImageId>& ids, DeletionMode mode)
{
	std::vector<std::pair<ImageId, QString>> files;
	for (const ImageId id : ids)
		if (const Image* image = find(id))
			files.emplace_back(id, image->imageFilePath());

	// The list may be changed or saved, and the app may be closed, during this loop: moving a file to Trash can process window messages on Windows
	std::vector<ImageId> deletedIds, failedIds;
	for (const auto& [id, path] : files)
	{
		if (deleteFile(path, mode))
		{
			deletedIds.push_back(id);
			_modified = true;
		}
		else
			failedIds.push_back(id);
	}

	removeImages(deletedIds);
	std::erase_if(failedIds, [this](ImageId id) { return !find(id); });
	return failedIds;
}
