# Backlog

- **Sorting in the image list**, in `QtImageListItem::operator<`:
  - Natural order for the "Name" and "Folder" columns, `img2` before `img10`: `NaturalSort` in qtutils compares that way.
  - The "bpp" column sorts as text, so `10.20` comes before `9.10`. It has to sort by number, as "Dimensions" and "Size" do.
- **Relative paths in image lists**, relative to the folder of the list file, so that a list can be moved together with its images. Needs a new
  version of the list format: older versions of the app would look for the images in another folder.
- **Switching in the order shown**: when not switching randomly, the app follows the order in which the images were added, but the window sorts the rows by
  name at first, so the user cannot see the order. For example, a command that puts the list in the order of the rows.
- **Finding similar images**, such as resized or recompressed copies, with a perceptual hash. The search for duplicates only finds files with identical
  contents. Would fit into the tool for managing duplicates, [#2](https://github.com/VioletGiraffe/desktop-wallpaper-switcher/issues/2).
