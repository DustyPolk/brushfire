# Bloodraw in C++

A small drawing app for Linux: a few brushes, a palette, and a canvas without edges. This is the app of `bloodraw`, which is
written in Blood, built again in C++ after its specification (`docs/cpp-spec.md` over there). Both open each other's drawings.

## Build and start

It needs a C++20 compiler, CMake 3.25, Ninja, SDL 3.4, libpng, libwebp and zstd. `zenity` picks files, and Noto Sans gives the letters.

    cmake --preset release
    cmake --build --preset release
    build/release/bloodraw [FILE]

## Check

    ./check.sh          all tests with GCC, Clang and the sanitizers

`PROGRESS.md` says how it was compared with the present app, and `NOTES.md` where the two differ.
