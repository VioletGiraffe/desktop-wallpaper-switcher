#pragma once

#include "image.h"
#include "compiler/compiler_warnings_control.h"
#include "container/chunked_deque.hpp"
#include "utility/callback_caller.hpp"

#include "3rdparty/ankerl/unordered_dense.h"

DISABLE_COMPILER_WARNINGS
#include <Qt>
RESTORE_COMPILER_WARNINGS

#include <cstdint>
#include <optional>
#include <vector>

// Identifies an image in the list. The same file added again gets another id.
enum class ImageId : uint64_t {};

// For comparing file paths. An image's path can change its case when the list is saved and loaded: it then starts with the path of the list's folder.
#ifdef _WIN32
inline constexpr Qt::CaseSensitivity PathCaseSensitivity = Qt::CaseInsensitive;
#else
inline constexpr Qt::CaseSensitivity PathCaseSensitivity = Qt::CaseSensitive;
#endif

struct ListedImage
{
	ImageId id;
	Image image;
};

enum class DeletionMode { Trash, Permanent };

struct ImageListWatcher {
	virtual void listCleared() = 0;
	virtual void imageAdded(ImageId id) = 0;
	// The image is still in the list
	virtual void imageAboutToBeRemoved(ImageId id) = 0;
	// After images were removed, or a list was loaded
	virtual void listChanged() = 0;
};

class ImageList : public CallbackCaller<ImageListWatcher>
{
public:
	ImageList() = default;
	ImageList(const ImageList&) = delete; // _positionById refers to the _images of this object
	ImageList& operator=(const ImageList&) = delete;

	// In the order for switching. References and iterators to an image stay valid until it is removed.
	const chunked_deque<ListedImage>& images () const;

	// Null if the image is not in the list
	const Image* find (ImageId id) const;
	// Requires an image in the list. Empty for the last one.
	std::optional<ImageId> following (ImageId id) const;

	void addImage (const Image& image);
	// Ids that are not in the list are ignored
	void removeImages (const std::vector<ImageId>& ids);
	// Requires an image in the list
	void setStretchMode (ImageId id, WPOPTIONS mode);

	// Deletes the files, and removes those deleted from the list. An absent file counts as deleted: the list may hold the same file twice.
	// Returns the images whose files could not be deleted. Ids that are not in the list are ignored.
	std::vector<ImageId> deleteFilesFromDisk (const std::vector<ImageId>& ids, DeletionMode mode);

	bool saveList (const QString& filename);
	// Also loads files of version 1, which the next save converts.
	// Returns the number of damaged entries. They are skipped, and the list then counts as modified.
	// Empty on failure, also if all entries are damaged: the current list then stays unchanged.
	std::optional<size_t> loadList (const QString& filename);
	// Whether the list has changed since it was last saved or loaded
	bool isModified () const;

private:
	ImageId append (const Image& image);

private:
	chunked_deque<ListedImage> _images;
	// Has exactly the images in _images. Must be rebuilt if their order changes.
	ankerl::unordered_dense::map<ImageId, chunked_deque<ListedImage>::iterator> _positionById;
	uint64_t _lastId = 0; // Never reset: an id must not come back while something may still refer to the image that had it
	bool _modified = false;
};
