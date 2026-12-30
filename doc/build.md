# Build, tests and releases

Setup and the basic commands are in the [README](../README.md). Architecture: [architecture.md](architecture.md).

## Projects

There are two qmake roots, so that the app builds without the tests: `WallpaperShuffler.pro` and `Tests.pro`. `global.pri` holds the
compiler settings and output directories for all projects, `cpputils` and `qtutils` included. New files in the source folders are picked
up on the next qmake run, which the scripts always do.

## Scripts

| Script | Does |
|---|---|
| `scripts\build.bat` | Builds the app. `-Configuration debug`, `-Rebuild` |
| `scripts\run_tests.bat` | Builds and runs the tests. `-Configuration debug`, `-BuildOnly`, `-NoBuild`, `-NoSplit`; other arguments go to Catch2 |
| `installer\create_installer.bat` | Builds the app and `installer\WallpaperShuffler.exe`. `-NoBuild` packs the app that is already built |
| `update_repository.bat`, `.sh` | Pulls the repository, then the latest default branch of every submodule |

- Release is the default configuration. Output goes to `bin\<configuration>`.
- The `.bat` files start the `.ps1` files beside them. The build scripts share `scripts\environment.ps1`, which finds Qt and MSVC.
- Exit codes of the build scripts: 1 for a build or test failure, 2 for an incomplete environment.
- On macOS: `scripts/build.sh` and `scripts/run_tests.sh`, with `debug` as the first argument for a debug build. They share
  `scripts/environment.sh`, which finds Qt. `installer/create_dmg.sh <Qt directory>` packs the release build.
- Linux: the same `.sh` build scripts, untested. There is no package.

## Tests

- The tests define their own `setDesktopWallpaper()`, so they cannot change the wallpaper. This only links while the
  `desktopwallpaper` source of the platform defines nothing else that is used elsewhere.
- Windows and dialogs are offscreen, and settings go to a temporary folder.
- On Windows, `run_tests` runs the tests in two processes at the same time, unless it gets `-NoSplit` or Catch2 arguments. Tests must therefore not
  share anything outside their own temporary folders.
- Each test case gets a fresh app from `AppFixture`. Its `DialogAnswers` closes every message box and file dialog; a message box that the
  test did not expect fails it.
- Not covered: the system calls that set the wallpaper, `main()`, how the system shows the tray icon, and the installer. On macOS, CI starts the
  packed app and checks that it switches wallpapers.

## App icon

`app-icon.ico` in `wpchanger_app/src/qt/resources` is generated and is used by the exe, the windows, the tray and the installer. After a change
to `app-icon.svg`, or to `app-icon-small.svg` for the 16 and 20 px sizes, run this in that folder (needs Python with Pillow and `resvg-py`):
`python ../../../../qtutils/scripts/svg_to_icons.py app-icon.svg app-icon.ico app-icon-small.svg`

`app-icon.icns` is the icon of the macOS app. It is generated with the same script: `... app-icon.svg app-icon.icns`.

## CI

`.github/workflows/CI.yml` runs the tests on Windows and macOS, then builds the installer and the DMG and uploads them. For a tag it also creates
a draft release with both, if both jobs succeed.

- **Windows** uses a trimmed Qt kit from `VioletGiraffe/qt-for-win`: a new Qt module may be missing there.
- **macOS** installs only the parts of Qt that the job lists: a new Qt module has to be added there. The DMG is for Apple Silicon only.

## Release

1. Set `VERSION` in `wpchanger_app/wpchanger_app.pro`. The exe, the macOS app, the installer and the About dialog take it from there.
2. Commit, tag the commit with the same number, and push both.
3. CI creates a draft release with the installer, the DMG and a list of the commits since the previous tag. Edit the notes and publish it.

The installer first removes the 32-bit versions (up to 1.1.0): a 64-bit installer does not detect them by itself.
