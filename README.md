# Brushfire

A small, fast drawing and painting app for Linux, on a canvas that has no edges.

[![A burning hillside under a full moon, painted in Brushfire from the first stroke to the last](docs/trailer.webp)](docs/trailer.mp4)

- **Brushes:** Ink, Pencil, Marker, Airbrush, Eraser and Blend, from 1 to 500 pixels wide. They follow the pressure and the tilt of a pen,
  and smooth the way of the hand as much as you like.
- **Layers** with opacity, Normal and Multiply, alpha lock and clipping masks.
- **Areas:** draw around something, and paint only goes in there. What is inside can be moved, resized and turned.
- **Shapes and fill:** lines, rectangles, ellipses and triangles that can still be changed, a stroke that turns into a clean shape, and a fill
  that does not leak through small gaps.
- **Reference images** beside, behind or above the drawing. They are never part of the exported picture.
- **Nothing gets lost:** what was not saved comes back after a crash.

Brushfire is young (version 0.1). It runs on Wayland and X11.

## Build and start

It needs a processor with AVX2 (most since 2013), GCC or Clang with C++20, CMake 3.25, Ninja, SDL 3.4, libpng, libwebp, zlib and zstd. While it runs,
`zenity` picks the files, and the letters come from Noto Sans or another usual font. On Arch Linux:

    sudo pacman -S --needed base-devel cmake ninja sdl3 libpng libwebp zlib zstd zenity noto-fonts

Then:

    cmake --preset release
    cmake --build --preset release
    build/release/brushfire [FILE...]

A file can be a drawing, or one with brushes, which are put into the library.

## Keys

| Key | What it does |
| --- | --- |
| `1` to `9` | the pinned brushes, at first Ink, Pencil, Marker, Airbrush, Eraser and Blend |
| Shift + `B`, Ctrl + `B` | the library with all brushes; the studio, to change the brush in the hand |
| `[` and `]` | size; with Shift the hardness, with Alt the smoothing |
| `E` | to the eraser and back |
| Shift + `E`, `U` | erase or blend with the brush in the hand, and stop |
| `X` | swap the two colors |
| `I` | pick a color from the canvas |
| Shift + click | a straight line from where the last stroke ended |
| `S` | turn the last stroke into a clean shape |
| `N`, `R`, `O`, `T` | line, rectangle, ellipse, triangle |
| `G` | fill |
| `M` | select an area; Shift + `M` changes between a free line, a rectangle and an ellipse |
| `K`, `J` | alpha lock and clipping mask of the marked layer |
| `B`, `C`, `L`, `V` | the panels: brush, colors, layers, references |
| `+`, `-`, `,`, `.`, `H` | zoom, turn and mirror the view |
| `F`, Ctrl + `0` | show all of the drawing; zoom to 100 % |
| Ctrl + `Z`, Ctrl + Shift + `Z` | undo and redo |
| Ctrl + `S`, Ctrl + `O`, Ctrl + `N`, Ctrl + `E` | save, open, new, export as PNG |
| Ctrl + `V`, Ctrl + Shift + `V` | paste an image, or pick one, as a reference |

## Where paint may go

- **Alpha lock** (`K`, or the button on the Layers panel): paint only goes on what the layer has already.
- **Clipping mask** (`J`, or the button beside that): the layer only shows where there is paint on the layer below. Several layers can be
  clipped to the same one. The layer that they are clipped to can still be changed.
- **Selected area** (`M`): draw a line around something, then take a brush. Paint only goes in there, on any layer. What is outside has
  stripes over it.
  - Shift adds to the area, and Alt takes away from it.
  - Ctrl + `I` turns it inside out. Ctrl + `D` or Escape ends it. Delete empties it on the marked layer.
  - As long as `M` is on, what the marked layer has in the area can be moved, resized and turned. Once it was moved, the area is gone.

## Files

Drawings are kept in files that end with `.brushfire`. Those from when the app was called Bloodraw (`.bloodraw`) open as well. Copies of what is
not saved yet are in `~/.local/state/brushfire`. Your brushes are in `~/.local/share/brushfire/brushes`, and the library exports a brush or a
whole set as a `.firebrush` file.

## Working on it

    ./check.sh          all tests with GCC, Clang and the sanitizers

`src/paint` is the engine and depends on nothing. `src/files` reads and writes, `src/look` draws the panels, and `src/app` is the app with its
window. `src/drive` runs the app by a script, without a screen: see `scripts/`. `src/bench` tells how long the engine takes for stamps and tiles.

- `docs/spec.md` says in full how the app works, and `NOTES.md` where it does something else by now.
- `docs/brushes.md` explains the brushes.
- `PROGRESS.md` tells what was checked and how, and what is open.
- `tools/trailer.py` paints and films the trailer above.
- `packaging/appimage.sh` makes an AppImage, which is one file that runs on Debian 12, Ubuntu 24.04 and what is newer. It says how to start it.

GitHub runs all tests for every push. For a release, set the version in `CMakeLists.txt` and push a tag with the same one, like `v0.1.0`. GitHub
tests it once more, makes the AppImage, and leaves a draft of the release for you to try and to publish.

## License

Copyright (C) 2026 DustyPolk

Brushfire is free software under the GNU General Public License, version 3. See `LICENSE`. It comes without any warranty.

The folders in `third_party/` hold work of other people under licenses of their own, which are beside it. `third_party/VERSIONS.md` lists them.
