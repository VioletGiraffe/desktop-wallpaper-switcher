#pragma once

#include "imagelist.h"

#include <vector>

class QWidget;
class WallpaperChanger;

// Moves the images' files to Trash, and removes the images from the list. Asks whether to permanently delete those that Trash does not take.
// Images whose files are missing stay in the list, with a warning.
// The caller owns the initial confirmation.
void moveImagesToTrashInteractive(WallpaperChanger& wpChanger, const std::vector<ImageId>& imageIds, QWidget* dialogParent);
