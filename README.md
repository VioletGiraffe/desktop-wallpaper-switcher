Giraffe's Wallpaper Shuffler
============================

A small piece of software for cycling desktop wallpaper at a regular interval on Windows and Mac. Has a wallpaper list manager and an image browser for quickly sifting through your heaps of wallpapers (and deleting those you don't like). Also has duplicate file detection, be it duplicate entries in the list or images under different names or paths that are actually the same.

Image lists are portable: if you keep the list (.wil file) in the same folder as your wallpapers (or in a folder above them) - you can rename that folder, move it to another drive, or copy it to another computer entirely and the list will still work (after opening from its new location).

### Building and running from source
Requires Qt 6 and, on Windows, the x64 MSVC toolset of a recent Visual Studio.

On Windows:
* Set the `QT_ROOT_DIR` environment variable to the Qt kit directory (the one that holds `bin\qmake.exe`), or set it in a git-ignored `scripts\local-env.ps1`: `$env:QT_ROOT_DIR = '...'`.
* Run `scripts\build.bat` to build `bin\release\WallpaperShuffler.exe`. Add `-Configuration debug` for a debug build.
* Run `scripts\run_tests.bat` to build and run the tests. They change neither your wallpaper nor the app's settings.
* Run `installer\create_installer.bat` to build the app and its installer. It needs Inno Setup 6.

For developers: [architecture](doc/architecture.md); [guidelines](doc/guidelines.md); [build, tests and releases](doc/build.md).

### Download
Supported platforms: 64-bit Windows 10 and 11; macOS 14.4+ on Apple Silicon.

**<a href="https://github.com/VioletGiraffe/desktop-wallpaper-switcher/releases/latest">Get the latest release</a>**

### First start on a Mac
The app needs a Mac with an Apple chip (M1 or newer). To check yours, open the Apple menu > About This Mac.

macOS blocks the app the first time, because it is not registered with Apple (that requires a paid developer account). You only need to allow it once:

1. Open the downloaded `WallpaperShuffler.dmg` and drag WallpaperShuffler onto the Applications folder next to it.
2. Open WallpaperShuffler from your Applications folder. macOS shows a warning that it could not check the app. Close the warning, but don't choose "Move to Trash".
3. Open the Apple menu > System Settings > Privacy & Security and scroll down to Security. Next to the message about WallpaperShuffler, click "Open Anyway". The button is only there for about an hour after step 2; if you don't see it, repeat step 2.
4. Confirm that you want to open the app, and enter your Mac password if asked.

Alternatively, replace steps 2-4 with one command. After step 1, open the Terminal app, paste this and press Return, then open WallpaperShuffler as usual:

```sh
xattr -dr com.apple.quarantine /Applications/WallpaperShuffler.app
```

It removes the mark that macOS puts on downloaded files, for this app only.

The app starts without a window: click its icon in the menu bar at the top of the screen to open it.

Steps 2-4 follow [Apple's instructions](https://support.apple.com/guide/mac-help/open-a-mac-app-from-an-unknown-developer-mh40616/mac) for apps from unknown developers. Only do this for apps you trust.
