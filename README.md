Desktop Wallpaper Switcher
==========================

A cross-platform (Windows / Mac OS X / Linux) tool for cycling desktop wallpaper at a regular interval. Has a wallpaper list manager and a simple image browser for quickly sifting through your heaps of wallpapers (and deleting those you don't like.)

### Building and running
Requires Qt 6 and, on Windows, the x64 MSVC toolset of a recent Visual Studio.

On Windows:
* Set the `QT_ROOT_DIR` environment variable to the Qt kit directory (the one that holds `bin\qmake.exe`), or set it in a git-ignored `scripts\local-env.ps1`: `$env:QT_ROOT_DIR = '...'`.
* Run `scripts\build.bat` to build `bin\release\WallpaperSwitcher.exe`. Add `-Configuration debug` for a debug build.
* Run `scripts\run_tests.bat` to build and run the tests. They change neither your wallpaper nor the app's settings.
* Run `installer\create_installer.bat` to build the app and its installer. It needs Inno Setup 6.

For developers: [architecture](doc/architecture.md); [guidelines](doc/guidelines.md); [build, tests and releases](doc/build.md).

### Download
Only Windows version is available for now (64-bit Windows 10 and 11).

**<a href="https://github.com/VioletGiraffe/desktop-wallpaper-switcher/releases/latest">Get the latest release for Windows</a>**

### Note
There's no implementation for setting the wallpaper on Mac and Linux yet, the rest (UI and cycling logic) should work.
