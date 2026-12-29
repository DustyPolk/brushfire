# Notes

Decisions, and places where the specification was unclear or differs from the present app. Numbers are sections of
`docs/cpp-spec.md` in the present app's repository.

## Decisions

- **2, libraries.** PlutoVG 1.3.3, stb_image 2.34, qoi.h and doctest 2.5.3 are copies in `third_party/`, so that a build needs no
  network. The versions are in `third_party/VERSIONS.md`.
- **3, borders.** Each module's tests link only what the module may use, and `tests/borders.sh` looks for includes that cross a border.
- **4, whole numbers.** `whole_number<Int>` cuts off, turns NaN into 0 and stops at the ends of the type, as the present app's
  conversions do.
- **5.5, 7.3 and 7.4, loops.** The loops over pixels go eight at a time with the vector types of GCC and Clang (`paint/eight.hpp`),
  because the compilers did not do that by themselves: the largest value of a row stops them without `-ffast-math`. The port code of
  the specification is in `tests/paint/port.hpp`, and `loop_tests` checks that both give the same bits.
- **7.5, constructor.** `Stroke` only paints its first dab or line in `touch_down()`, as 8.6 asks for.
- **8.1, `Drawing`.** The fields can only be read from outside. The stroke is held by a pointer, since it refers to a sheet.
- **14.2, saving.** The new file is written beside the old one as `.bloodraw-PID-N`, and renamed. For exports the disk is not waited for,
  as in the present app.
- **14.5, PPM.** Read by a port of the present app's reader instead of stb_image, which makes white darker in files whose largest value is
  not 255 (252 instead of 255 at 100, 238 at 15).
- **14.5, GIF.** Pictures smaller than their canvas were compared with the present app and are the same.
- **Tools.** `tools/bloodraw_files.py` reads drawings and PNG files without any code of the app, for comparisons. `repack`, `pixels` and
  `fuzz` are small programs for tests; the app does not need them.

## Better than the present app, as the specification asks

- **14.2.** Saving keeps the access rights of a file, and its owner where that is allowed. The present app makes a new file with the usual rights.
- **14.2.** Saving through a link changes the file behind it. The present app replaces the link by a file.

## Where the specification was unclear or wrong

- **14.5, JPEG.** The decoders differ: with stb_image some pixels are up to 4 of 255 levels away from the present app's. Drawings keep the
  JPEG file itself, so files stay the same; only the pixels on the screen and in exports differ by that much.
- **14.3.** The compressed bytes of a tile are not those of the present app, as the zstd versions differ. Unpacked they are equal.
