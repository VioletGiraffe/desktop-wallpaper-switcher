#pragma once

#include "image.h"
#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QString>
RESTORE_COMPILER_WARNINGS

// Only implemented for Windows, always fails elsewhere
bool setDesktopWallpaper(const QString& imagePath, WPOPTIONS displayMode);
