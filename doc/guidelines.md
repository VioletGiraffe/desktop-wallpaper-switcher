# Programming guidelines

For new and changed code. Some older code does not follow them yet. The rules on images and threads are in
[architecture.md](architecture.md).

## C++ and Qt

- **Assertions:** `assert_r` and its variants from `assert/advanced_assert.h` (cpputils), not `<cassert>`. They log and continue, also in
  release builds. `assert_and_return_r` is an early return as well. The user can see the log with Help > Report a Bug.
- **Containers:** `std::vector`, not `QList`, except where a Qt function takes or returns one.
- **Connections:** `&Class::signal`, not `SIGNAL()` and `SLOT()`: the compiler then checks them.
- **Qt includes** go between `DISABLE_COMPILER_WARNINGS` and `RESTORE_COMPILER_WARNINGS`.
- **Headers** start with `#pragma once`.
- **The system calls that set the wallpaper** are in `desktopwallpaper.cpp` and `desktopwallpaper_mac.mm`, and nowhere else. The rest of the code has to
  build and work on macOS and Linux too; a small condition for one platform is fine where it is needed.
- **Colours** in code come from the widget's palette at the time of painting, never from a constant or a stored value: the theme can change
  while the windows are open. The values are in `theme.cpp`.
- **Special characters** in the interface: only those that Segoe UI has, or an icon. For any other character Qt 6.12 loads all installed fonts to
  find one that has it, and on Windows that takes about 16 MB of memory until the app exits. In a status bar even a hidden
  widget causes it, because the bar measures all of its widgets.
- Known Qt pitfalls: [images](../qtutils/docs/qt-image-quirks.md), [icons](../qtutils/docs/qt-icon-quirks.md),
  [styling](../qtutils/docs/qt-styling-quirks.md), [reading files](../qtutils/docs/qt-io-quirks.md).

## Dialogs and menus

An open dialog or menu runs an event loop, so the list and the selection can change behind it. Collect the ids to work on before opening
it, and check afterwards that the images are still in the list.

## Deleting files

- Code that selects images for the user replaces the selection, never adds to it: the user may delete everything that is selected.
- A window that only reads dropped files accepts the drag and the drop with `WidgetUtils::acceptDropAsCopy()` (qtutils), never with
  `acceptProposedAction()`: with Shift held that is a move, after which Explorer deletes the originals.
- Two paths can lead to the same file, for example with other letter case. Compare files with `std::filesystem::equivalent()`.

## Tests

- A change in behaviour comes with a test that fails without it.
- Test names must not contain `,`, `[`, `]` or a backslash, which are Catch2 syntax: no test runs then.
- Tests create and delete files only in their own folder, and never move one to Trash successfully: it would end up in the real one.
- Wait for a result with `waitUntil()`. A fixed wait is only for something the test cannot observe, such as a thread opening a file.
