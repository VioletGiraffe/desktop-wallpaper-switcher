#include "imagelist.h"

DISABLE_COMPILER_WARNINGS
#include <QDebug>
#include <QFile>
RESTORE_COMPILER_WARNINGS

#include <algorithm>
#include <filesystem>
#include <fstream>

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
	_list = newList;

	invokeCallback(&ImageListWatcher::listChanged, invalid_index);
}

void ImageList::clear()
{
	invokeCallback(&ImageListWatcher::listCleared);
	_list.clear();
}

bool ImageList::empty() const
{
	return _list.empty();
}

Image &ImageList::operator [](size_t index)
{
	return _list[index];
}

const Image &ImageList::operator [](size_t index) const
{
	return _list[index];
}

bool ImageList::saveList( const QString& filename ) const
{
	std::ofstream file(std::filesystem::path{ filename.toStdU16String() }, std::ios_base::binary);
	if (!file.is_open())
		return false;

	for (size_t i = 0; i < _list.size(); ++i)
	{
		const QByteArray path = _list[i].imageFilePath().toUtf8();
		const int pathSize = static_cast<int>(path.size());
		file.write((const char*)&pathSize, sizeof (pathSize));
		file.write(path.constData(), path.size());
		file.write((const char*)&_list[i].params(), sizeof(ImgParams));
	}

	return true;
}

bool ImageList::loadList( const QString& filename )
{
	std::ifstream file(std::filesystem::path{ filename.toStdU16String() }, std::ios_base::binary);
	if (!file.is_open())
		return false;

	clear();

	char path[3000] = {0};
	int pathLength = 0;
	file.read((char*)&pathLength, sizeof (pathLength));
	if (pathLength >= sizeof(path) / sizeof(char))
		return false; // Path is too long

	file.read(path, pathLength);
	while (!file.eof())
	{
		const QString imageFileName = QString::fromUtf8(path, pathLength);
		ImgParams params;
		file.read((char*)&params, sizeof(params));
		_list.push_back(Image(imageFileName, params));
		file.read((char*)&pathLength, sizeof (pathLength));
		file.read(path, pathLength);
	}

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

	// _list may change during this loop: moving a file to Trash can process window messages on Windows
	std::vector<qulonglong> deletedIds;
	for (const Image& image : images)
		if (deleteFile(image.imageFilePath(), mode))
			deletedIds.push_back(image.id());

	const size_t numRemoved = std::erase_if(_list, [&deletedIds](const Image& image) { return std::ranges::contains(deletedIds, image.id()); });
	if (numRemoved > 0)
		invokeCallback(&ImageListWatcher::listChanged, invalid_index);

	std::vector<qulonglong> failedIds;
	for (const Image& image : _list)
		if (std::ranges::contains(images, image.id(), &Image::id))
			failedIds.push_back(image.id());
	return failedIds;
}
