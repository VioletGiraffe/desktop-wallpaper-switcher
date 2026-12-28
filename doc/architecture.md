# Architecture

For developers. See also [guidelines.md](guidelines.md), [build.md](build.md) and [backlog.md](backlog.md).

## Projects

| Project | Contents |
|---|---|
| `image/` | `Image`: a file with its stored parameters (`ImgParams`) and an id. The display modes |
| `wpchanger/` | The logic without UI: `ImageList`, `WallpaperChanger`, `setDesktopWallpaper()` |
| `wpchanger_app/` | The Qt Widgets app |
| `tests/` | Catch2 tests; the app's sources are compiled in |
| `qtutils/`, `cpputils/`, `cpp-template-utils/` | Shared libraries, submodules |

The code is kept portable: only `setDesktopWallpaper()` has no implementation outside Windows, and always fails there. The macOS and Linux builds
are untested since the move to Qt 6.12.

## Main classes

- `WallpaperChanger` - the current wallpaper, the switching order, the history and the countdown. `main()` creates it and passes it to
  the windows, which it must outlive.
- `ImageList` - the list, its file format and the deletion of image files. Owned by `WallpaperChanger`, its only user.
- `MainWindow` - the list and the tray icon. The app lives in the tray, so closing the last window does not quit it.
  Every way to quit asks about unsaved changes on `QEvent::Quit`, in `MainWindow::eventFilter()`. A system shutdown asks earlier, on
  `commitDataRequest`, where the platform allows questions there (Windows, X11): Windows can no longer be stopped on `QEvent::Quit`.
- `ImageBrowserWindow` - thumbnails, only for the tiles in view, decoded at their final size in screen pixels. Up to 512 MB of them are kept.
  They and the tiles exist only while the window is open.
- `DuplicateFileSearch` - finds different files with the same contents.
- `moveImagesToTrashInteractive()` - every deletion the user asks for goes through it.
- `ScopedApplicationLog` (qtutils) - keeps Qt messages and failed assertions in memory, for Help > Report a bug. Nothing is written to disk.

`WallpaperChanger` reports to the windows and `DuplicateFileSearch` through the `WallpaperWatcher` interface (`CallbackCaller` in cpp-template-utils). A subscriber
must unsubscribe before it is destroyed.

## Look

The app looks the same on every platform: Qt's Fusion style with the colours and the stylesheet in `theme.cpp`, light or dark as the
system is. `installTheme()` applies them, and again whenever the system's setting changes. In a high contrast mode the system's own colours
are used, without the stylesheet.

The icons are single-colour SVGs in `resources/theme`, drawn in the theme's colours: `themeIcon()` for actions, `themeIconUrl()` (qtutils) in
the stylesheet.

The rows of the image list and the tiles of the image browser are painted by delegates (`ImageListDelegate`, `TileDelegate`), not by the
stylesheet.

## Images

Refer to an image by its id, not its index, wherever the list can change in between: while a dialog is open or in a queued call.
An id is new each time the image is added or loaded, so it is never saved. The settings store paths.

## Threads

Only two things run outside the UI thread, and neither may touch the list or a widget there:
- Thumbnail decoding, on a `QThreadPool` that `ImageBrowserWindow` owns.
- `DuplicateFileSearch`, on one `CInterruptableThread`.

Both work on copies and deliver results by queued calls. Both stop reading between `aboutToDeleteFiles()` and `finishedDeletingFiles()`,
because Windows neither moves nor deletes an open file. New code that opens image files in the background has to do the same.

## Stored data

- **Settings:** `QSettings`, organization `VGSoft`, application `WPChanger`. The keys are in `settings.h`, except those of the
  main window's layout, which `CPersistenceEnabler` (qtutils) stores.
- **Image lists (`.wil`):** the marker `WIL2`, then one record per image: the path's length in bytes, the path in UTF-8, width, height,
  file size and display mode. All numbers are 32-bit little-endian. Existing files fix the values of `WPOPTIONS`: only add new ones.
  - Version 1 is loaded but no longer written. It has no marker, and an unused number before the display mode.
  - Versions of the app that only read version 1 report a newer file as damaged. A new format version needs another marker.
- **`Wallpaper.jpg`**, in the app's local data folder: a copy of the current wallpaper, if Windows may be unable to read its format
  (`fileReadableByWindows()`). Windows does not report this: without the optional WebP Image Extensions, setting a WebP file returns
  success and leaves the desktop without a picture.
