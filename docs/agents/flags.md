# Country flags

The countries' flags are drawn from outlines at any size, there are no images: `FlagUtil` (`src/ui/util/flagutil.h`) reads `src/assets/flags/flags.bin` (the resource `:/flags/flags.bin`, kept unpacked in the memory since the first flag) and draws a flag into a `QImage`; `FlagIconEngine` (a `QIconEngine`) gives it to the icons of any size, DPI and mode by `QPixmapCache`.

- A flag's icon path is `:/flags/<code>.png` (`FlagUtil::iconPath()`), empty without the country's flag. There is no such file: it's `IconCache`'s key, and the name of the user's own image (`./flags/de.png`, used while the `./icons` folder exists: `adjustFilePath()`; the wiki's `Custom-icons.md`). So take a flag by `IconCache` only, not by `QIcon(path)`.
- The own images are for the icons only: the graph's flag (`GraphFlagItem`) is always drawn from the outlines, by `FlagIconEngine` without `IconCache`.
- The unknown country (`FORT_COUNTRY_UNKNOWN`) is the `ZZ` flag.
- A flag is 4:3 (`FlagUtil::flagSize()`), so an icon of 16x16 is a pixmap of 16x12, centered by `QIcon::paint()`. The edge's pixel is darkened: else a white flag has no edge on a white background.

## flags.bin

Made by the converter `<dev-tools>/flagvec` from the SVG files of `flag-icons` 7.6.0 (MIT: `src/assets/flags/LICENSE`, installed with the program) and the own `zz.svg`; its README has the steps to update the flags. The small details of the coats of arms are lost on purpose (the tolerance of 1.2 of 256 pixels); a gradient is its average color.

The integers are varints (7 bits a byte, the lower ones first, the high bit: more bytes), the signed ones zigzag-encoded. The coordinates are of the 256x192 field in 1/4 of its pixel; each point is the difference with the previous one of its shape (the first one with 0,0).

- The file: the count of flags; for each one, by the code's order, its two upper case letters (a byte each), its data's size and the data.
- A flag's data: the count of shapes, painted in their order.
- A shape: the color (4 bytes: R, G, B, A), `outlines << 1 | winding` (the fill rule), the outlines.
- An outline: the start point, the count of runs; a run: `segments << 1 | cubic` and its segments: a line's end point, or a cubic curve's two control points and the end one.

A change of the format changes both the converter and `flagutil.cpp`: there is no version. On a bad code or size (the file is cut) there are no flags (the lists show the code's text), of a flag: no image. `FlagUtilTest` draws all of them.

`rcc` leaves the file uncompressed by default (it requires 70% to be saved), so `fort_flags.qrc` sets its `threshold`.
