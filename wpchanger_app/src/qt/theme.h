#pragma once

// Gives the application its own look, the same on every platform: light or dark as the system is, now and whenever that changes.
// Call once, right after constructing the QApplication.
void installTheme();

// Shows the light or the dark look until the system's setting changes. Windows that are already open change too.
void applyTheme(bool dark);
