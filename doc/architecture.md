# Architecture

For developers. See also [guidelines.md](guidelines.md), [build.md](build.md) and [backlog.md](backlog.md).

## Projects

| Project | Contents |
|---|---|
| `image/` | `Image`: a file with its stored parameters (`ImgParams`). The display modes |
| `wpchanger/` | The logic without UI: `ImageList`, `WallpaperChanger`, `setDesktopWallpaper()` |
| `wpchanger_app/` | The Qt Widgets app: `main()`, and the UI in `src/qt` |
| `wpchanger_ui/` | Only a project file: builds `wpchanger_app/src/qt` as a library, which the app and the tests link |
| `tests/` | Catch2 v2 tests |
| `qtutils/`, `cpputils/`, `cpp-template-utils/` | Shared libraries, submodules |

The code is kept portable: only `setDesktopWallpaper()` has no implementation on Linux, and always fails there. CI builds and
tests the app on Windows and macOS. The Linux build is untested since the move to Qt 6.12.

## Main classes

- `WallpaperChanger` - the current wallpaper, the switching order, the history and the countdown. `main()` creates it and passes it to
  the windows, which it must outlive.
- `ImageList` - the list, the ids of the images, the file format and the deletion of image files. Owned by `WallpaperChanger`, its only user.
- `MainWindow` - the list and the tray icon. The app lives in the tray, so closing the last window does not quit it.
  Every way to quit asks about unsaved changes on `QEvent::Quit`, in `MainWindow::eventFilter()`. A system shutdown asks earlier, on
  `commitDataRequest`, where the platform allows questions there (Windows, X11): Windows can no longer be stopped on `QEvent::Quit`.
- `ImageBrowserWindow` - a tile with a thumbnail for every image. The tiles and thumbnails exist only while the window is open.
- `ThumbnailLoader` - decodes thumbnails for the window that owns it, only for the images in view, at their final size in screen pixels.
  Keeps them up to a limit that the window sets.
- `DuplicatesWindow` - shows the sets that `DuplicateFileSearch` has found, or the files that are in the list more than once. The user keeps one
  file or entry of each set and removes the others.
- `DuplicateFileSearch` - finds different files with the same contents. Compares only files of the same size, byte by byte.
- `moveImagesToTrashInteractive()` - every deletion the user asks for goes through it.
- `ScopedApplicationLog` (qtutils) - keeps Qt messages and failed assertions in memory, for Help > Report a Bug. Nothing is written to disk.

`WallpaperChanger` reports to the windows, `ThumbnailLoader` and `DuplicateFileSearch` through the `WallpaperWatcher` interface
(`CallbackCaller` in cpp-template-utils). A subscriber must unsubscribe before it is destroyed.

## Look

The app looks the same on every platform: Qt's Fusion style with the colours and the stylesheet in `theme.cpp`, light or dark as the
system is. `installTheme()` applies them, and again whenever the system's setting changes. In a high contrast mode the system's own colours
are used, without the stylesheet.

The icons are single-colour SVGs in `resources/theme`, drawn in the theme's colours: `themeIcon()` for actions, `themeIconUrl()` (qtutils) in
the stylesheet.

The rows of the image list, the tiles of the image browser and parts of the duplicates window are painted by delegates (`ImageListDelegate`,
`TileDelegate`, `DuplicatesDelegate`), not by the stylesheet.

## Images

`ImageList` holds the images in the order for switching. That container is the only source: the rows, the tiles and everything else are made from it.
The main window sorts only its rows. Their "#" column shows the place in the order for switching.

Refer to an image by its `ImageId`, never by a position. The list gives out a new id each time an image is added or loaded, so ids are never saved:
the settings store paths. While a dialog is open or in a queued call the image can leave the list: check with `containsImage()` afterwards.

## Threads

Only two things run outside the UI thread, and neither may touch the list or a widget there:
- Thumbnail decoding, on a `QThreadPool` that `ThumbnailLoader` owns.
- `DuplicateFileSearch`, on one `CInterruptableThread`.

Both work on copies and deliver results by queued calls. Both stop reading between `aboutToDeleteFiles()` and `finishedDeletingFiles()`,
because Windows neither moves nor deletes an open file. New code that opens image files in the background has to do the same.

## Stored data

- **Settings:** `QSettings`, organization `VGSoft`, application `Giraffe's Wallpaper Shuffler`. The keys are in `settings.h`, except those of
  the main window's layout, which `CPersistenceEnabler` (qtutils) stores.
  - Versions up to 1.1.0 used the application name `WPChanger`. `main()` moves their settings to the current name.
- **Image lists (`.wil`):** UTF-8 text with one JSON object per line (JSONL). The first line has the format's name and version, every other line is one
  image: `{"fileSize":2973696,"height":2160,"mode":"fill","path":"Nature/canyon.jpg","width":3840}`.
  - Paths are relative to the folder of the list file for images in it or below, so that the folder can be moved with its images. Other paths are
    absolute. In memory every path is absolute.
  - Only the path is required. Missing sizes are read from the image file, and a missing mode is `fit`.
  - A new field needs no new version: older versions of the app skip it, but lose it when they save. Raise the version only for a change
    that they would misunderstand. They refuse a file with a later version.
  - Damaged lines are skipped and reported.
  - Version 1, a binary format, is loaded but no longer written. Its files fix the values of `WPOPTIONS`.
- **`Wallpaper.jpg`**, in the app's local data folder: a copy of the current wallpaper, if Windows may be unable to read its format
  (`fileReadableBySystem()`). Windows does not report this: without the optional WebP Image Extensions, setting a WebP file returns
  success and leaves the desktop without a picture.
  - On macOS the name is `Wallpaper <time>` with the extension of the image: macOS does not reliably show a new picture under the path of the
    current wallpaper. An image that is set again while it is the wallpaper is copied for the same reason. Setting a wallpaper deletes the
    earlier copies.
- **Tile on macOS:** the system cannot tile, so `displayModeOnThisSystem()` shows and uses Center instead. The list keeps `tile`.
