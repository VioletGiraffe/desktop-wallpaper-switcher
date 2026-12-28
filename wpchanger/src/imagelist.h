#pragma once

#include "image.h"
#include "utility/callback_caller.hpp"

#include <limits>
#include <vector>

const size_t invalid_index = std::numeric_limits<size_t>().max();
const qulonglong invalid_id = std::numeric_limits<qulonglong>().max();

enum class DeletionMode { Trash, Permanent };

struct ImageListWatcher {
	virtual void listCleared() = 0;
	// addedIndex: the image added at the end of the list, invalid_index after any other change
	virtual void listChanged(size_t addedIndex) = 0;
};

class ImageList : public CallbackCaller<ImageListWatcher>
{
public:
	ImageList();

	size_t size () const;
	void addImage (const Image& image);
	void removeImages (const std::vector<size_t>& indexes);
	void clear ();
	bool empty () const;
	Image& operator[] (size_t index);
	const Image& operator[] (size_t index) const;

	// Deletes the files, and removes those deleted from the list. An absent file counts as deleted: the list may hold the same file twice.
	// Returns the IDs of the images whose files could not be deleted.
	std::vector<qulonglong> deleteFilesFromDisk (const std::vector<size_t>& indexes, DeletionMode mode);

	bool saveList (const QString& filename) const;
	bool loadList (const QString& filename);

private:
	std::vector<Image> _list;
};
