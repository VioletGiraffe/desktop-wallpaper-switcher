#pragma once

#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QtGlobal>
RESTORE_COMPILER_WARNINGS

#include <vector>

class QWidget;
class WallpaperChanger;

// Moves the images' files to Trash, and removes the images from the list. Asks whether to permanently delete those that Trash does not take.
// Images whose files are missing stay in the list, with a warning.
// The caller owns the initial confirmation.
void moveImagesToTrashInteractive(WallpaperChanger& wpChanger, const std::vector<qulonglong /*ids*/>& imageIds, QWidget* dialogParent);
