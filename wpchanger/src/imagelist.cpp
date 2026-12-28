#include "imagelist.h"

DISABLE_COMPILER_WARNINGS
#include <QByteArray>
#include <QDebug>
#include <QFile>
#include <QSaveFile>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <utility>

// The first bytes of a list file, except in version 1, which starts with the first image's path length.
// Must be a number above MaxPathLength when read as a length: loading in old versions of the app then fails.
static const QByteArray FormatMarker = "WIL2";
// In bytes of UTF-8. The longest path that Windows allows has 32767 UTF-16 characters, each of which takes up to 3 bytes.
static constexpr int MaxPathLength = 32767 * 3;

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

	const auto writeInt = [&file](int value) { file.write(reinterpret_cast<const char*>(&value), sizeof(value)); };

	file.write(FormatMarker);
	for (const Image& image : _list)
	{
		const QByteArray path = image.imageFilePath().toUtf8();
		writeInt(static_cast<int>(path.size()));
		file.write(path);

		const ImgParams& params = image.params();
		writeInt(params._width);
		writeInt(params._height);
		writeInt(params._fileSize);
		writeInt(params._wpDisplayMode);
	}

	// Also fails if any of the writes failed; the old file then stays
	if (!file.commit())
		return false;

	_modified = false;
	return true;
}

bool ImageList::loadList( const QString& filename )
{
	QFile file(filename);
	if (!file.open(QIODevice::ReadOnly))
		return false;

	const auto readInt = [&file](int& value) { return file.read(reinterpret_cast<char*>(&value), sizeof(value)) == sizeof(value); };

	const bool isVersion1 = file.peek(FormatMarker.size()) != FormatMarker;
	if (!isVersion1)
		file.skip(FormatMarker.size());

	decltype(_list) newList;
	bool cutShort = false;
	while (!file.atEnd())
	{
		int pathLength = 0;
		cutShort = !readInt(pathLength);
		if (cutShort)
			break;

		if (pathLength < 0 || pathLength > MaxPathLength)
			return false;

		const QByteArray path = file.read(pathLength);
		ImgParams params;
		int unusedImageFormat = 0; // Only in version 1
		int displayMode = 0;
		cutShort = path.size() != pathLength
			|| !readInt(params._width) || !readInt(params._height) || !readInt(params._fileSize)
			|| (isVersion1 && !readInt(unusedImageFormat))
			|| !readInt(displayMode);
		if (cutShort)
			break;

		if (std::ranges::contains(AllDisplayModes, static_cast<WPOPTIONS>(displayMode)))
			params._wpDisplayMode = static_cast<WPOPTIONS>(displayMode);

		newList.push_back(Image(QString::fromUtf8(path), params));
	}

	if (cutShort && newList.empty())
		return false;

	_modified = cutShort;
	_list.clear();
	invokeCallback(&ImageListWatcher::listCleared);
	_list = std::move(newList);
	invokeCallback(&ImageListWatcher::listChanged, invalid_index);
	return true;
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
