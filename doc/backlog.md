# Backlog

- **Sorting in the image list**, in `QtImageListItem::operator<`:
  - Natural order for the "Name" and "Folder" columns, `img2` before `img10`: `NaturalSort` in qtutils compares that way.
  - The "bpp" column sorts as text, so `10.20` comes before `9.10`. It has to sort by number, as "Dimensions" and "Size" do.
- **Relative paths in image lists**, relative to the folder of the list file, so that a list can be moved together with its images. Needs a new
  version of the list format: older versions of the app would look for the images in another folder.
