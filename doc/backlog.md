# Backlog

- **Sorting in the image list**, in `QtImageListItem::operator<`:
  - Natural order for the "Name" and "Folder" columns, `img2` before `img10`: `NaturalSort` in qtutils compares that way.
  - The "bpp" column sorts as text, so `10.20` comes before `9.10`. It has to sort by number, as "Dimensions" and "Size" do.
