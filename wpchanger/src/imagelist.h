#pragma once

#include "image.h"
#include "utility/callback_caller.hpp"

#include <limits>
#include <optional>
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
	const Image& operator[] (size_t index) const;
	void setStretchMode (size_t index, WPOPTIONS mode);

	// Deletes the files, and removes those deleted from the list. An absent file counts as deleted: the list may hold the same file twice.
	// Returns the IDs of the images whose files could not be deleted.
	std::vector<qulonglong> deleteFilesFromDisk (const std::vector<size_t>& indexes, DeletionMode mode);

	bool saveList (const QString& filename);
	// Also loads files of version 1, which the next save converts.
	// Returns the number of damaged entries. They are skipped, and the list then counts as modified.
	// Empty on failure, also if all entries are damaged: the current list then stays unchanged.
	std::optional<size_t> loadList (const QString& filename);
	// Whether the list has changed since it was last saved or loaded
	bool isModified () const;

private:
	std::vector<Image> _list;
	bool _modified = false;
};
