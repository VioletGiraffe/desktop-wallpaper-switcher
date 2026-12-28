#pragma once

#include "image.h"
#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QSize>
#include <QString>
RESTORE_COMPILER_WARNINGS

// In pixels, enough for every screen: they all show the same wallpaper
QSize sizeCoveringEveryScreen();

// Returns imagePath if the system can read the file's format. Otherwise saves a JPEG copy of the image to copyPath and returns copyPath. Empty on failure.
// The copy has the image's size, with two exceptions: images with a side over 30000 pixels, and SVG images unless displayMode is CENTERED or TILED.
// Their copy covers a screen of screenSize pixels if displayMode is FILL or STRETCHED, and fits in it otherwise. The proportions stay the same.
QString fileReadableBySystem(const QString& imagePath, const QString& copyPath, QSize screenSize, WPOPTIONS displayMode);
