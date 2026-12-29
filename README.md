# Bloodraw in C++

A small drawing app for Linux: a few brushes, a palette, and a canvas without edges. This is the app of `bloodraw`, which is
written in Blood, built again in C++ after its specification (`docs/cpp-spec.md` over there). Both open each other's drawings.

## Build and start

It needs a C++20 compiler, CMake 3.25, Ninja, SDL 3.4, libpng, libwebp and zstd. `zenity` picks files, and Noto Sans gives the letters.

    cmake --preset release
    cmake --build --preset release
    build/release/bloodraw [FILE]

## Brushes

Each tool keeps its own settings.

- **Size** and **Opacity:** the sliders on the toolbar. `[` and `]` change the size.
- **Smoothing:** the third slider on the toolbar, or Alt+`[` and Alt+`]`.
- **Hardness** and **Flow:** the sliders on the Brush panel. Shift+`[` and Shift+`]` change the hardness. Blend has no flow.
- **Straight line:** Shift+click draws from where the last stroke ended.

## Where paint may go

- **Alpha lock** (`K`, or the button on the Layers panel): paint only goes on what the layer has already.
- **Clipping mask** (`J`, or the button beside that): the layer only shows where there is paint on the layer below. Several layers can be
  clipped to the same one. The layer that they are clipped to can still be changed.
- **Selected area** (`M`): draw a line around something, then take a brush. Paint only goes in there, on any layer. What is outside has
  stripes over it.
  - `Shift+M` changes between a free line, a rectangle and an ellipse. Shift adds to the area, and Alt takes away from it.
  - `Ctrl+I` turns it inside out. `Ctrl+D` or Escape ends it. Delete empties it on the marked layer.
  - As long as `M` is on, what the marked layer has in the area can be moved, resized and turned. Once it was moved, the area is gone.

## Check

    ./check.sh          all tests with GCC, Clang and the sanitizers

`PROGRESS.md` says how it was compared with the present app, and `NOTES.md` where the two differ.
