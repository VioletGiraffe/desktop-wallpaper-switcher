#pragma once

#include "image.h"
#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QString>
RESTORE_COMPILER_WARNINGS

// On every screen. Only implemented for Windows and macOS, always fails elsewhere.
bool setDesktopWallpaper(const QString& imagePath, WPOPTIONS displayMode);
