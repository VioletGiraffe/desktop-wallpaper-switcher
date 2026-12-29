#ifndef SETTINGS_H
#define SETTINGS_H

// Interval between switching wallpapers
#define SETTINGS_INTERVAL "Interval"
#define SETTINGS_DEFAULT_INTERVAL 3600 // Seconds

// Determines whether to switch WPs in order or randomly
#define SETTINGS_RANDOMIZE "Randomize"
#define SETTINGS_DEFAULT_RANDOMIZE true

// Start switching when the program starts
#define SETTINGS_START_SWITCHING_ON_STARTUP "AutostartSwitching"
#define SETTINGS_DEFAULT_AUTOSTART true

// Path to the active image list file
#define SETTINGS_IMAGE_LIST_FILE "ActiveImageList"

// Previous state
#define SETTINGS_CURRENT_WALLPAPER "CurrentWallpaper" // Image file path, empty if none
#define SETTINGS_NEXT_WALLPAPER    "NextWallpaperInOrder" // Image file path, empty to start over
#define SETTINGS_TIME_TO_SWITCH    "TimeToSwitch" // Seconds

// Versions up to 1.1.0 stored the settings under the application name WPChanger.
// Moves them to the current application name, unless it already has settings.
// Must run after the organization and application names are set, and before anything reads a setting.
void moveSettingsFromOldAppName();

#endif // SETTINGS_H
