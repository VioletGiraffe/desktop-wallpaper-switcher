#pragma once

#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include <QIcon>
#include <QString>
RESTORE_COMPILER_WARNINGS

// Gives the application its own look, the same on every platform: light or dark as the system is, now and whenever that changes.
// Call once, right after constructing the QApplication, and before using any file of resource.qrc: this makes them available.
void installTheme();

// Shows the light or the dark look until the system's setting changes. Windows that are already open change too.
void applyTheme(bool dark);

// The icon in resources/theme/<name>.svg, in the color of the text on buttons. It follows a change of the theme.
[[nodiscard]] QIcon themeIcon(const QString& name);
