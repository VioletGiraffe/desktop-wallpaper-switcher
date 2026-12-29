#pragma once

#include "imagelist.h"
#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QString>
RESTORE_COMPILER_WARNINGS

#include <vector>

class QWidget;
class WallpaperChanger;

// Moves the images' files to Trash, and removes the images from the list. Asks whether to permanently delete those that Trash does not take.
// Images whose files are missing stay in the list, with a warning.
// The caller owns the initial confirmation.
void moveImagesToTrashInteractive(WallpaperChanger& wpChanger, const std::vector<ImageId>& imageIds, QWidget* dialogParent);

// The paths of the first few images, one per line, and the number of the others. All images must be in the list.
QString pathListForMessage(const WallpaperChanger& wpChanger, const std::vector<ImageId>& imageIds);
