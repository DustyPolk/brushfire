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

## Where the specification was unclear or wrong
