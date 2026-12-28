#pragma once

#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QString>
RESTORE_COMPILER_WARNINGS

// Returns imagePath if Windows can read the file's format. Otherwise saves a JPEG copy of the image to copyPath and returns copyPath. Empty on failure.
QString fileReadableByWindows(const QString& imagePath, const QString& copyPath);
