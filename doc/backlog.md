# Backlog

- **Sorting in the image list**, in `QtImageListItem::operator<`:
  - Natural order for the "Name" and "Folder" columns, `img2` before `img10`: `NaturalSort` in qtutils compares that way.
  - The "bpp" column sorts as text, so `10.2` comes before `9.1`. It has to sort by number, as "Dimensions" and "Physical size" do.
- **Long names in the image list:** elide them in the middle. One long name now pushes the other columns out of view, because
  `MainWindow::updateImageList()` widens "Name" to its longest entry on every list change. Its width therefore needs a limit too.
- **Compiler-checked connections in `MainWindow`:** most still use `SIGNAL()` and `SLOT()`, whose mistakes only show at run time. Until then
  the test "Every signal connection of the main window resolves" finds them.
