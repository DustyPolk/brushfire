# Notes

Decisions, and places where the specification was unclear or differs from the present app. Numbers are sections of
`docs/cpp-spec.md` in the present app's repository.

## Decisions

- **2, libraries.** PlutoVG 1.3.3, stb_image 2.34, qoi.h and doctest 2.5.3 are copies in `third_party/`, so that a build needs no
  network. The versions are in `third_party/VERSIONS.md`.
- **3, borders.** Each module's tests link only what the module may use, and `tests/borders.sh` looks for includes that cross a border.
- **4, whole numbers.** `whole_number<Int>` cuts off, turns NaN into 0 and stops at the ends of the type, as the present app's
  conversions do.

## Where the specification was unclear or wrong
