# Brushfire

A small, fast drawing and painting app for Linux, on a canvas that has no edges.

[![The Mona Lisa in front of a full moon and burning hills, painted in Brushfire from the first pencil line to the last hair](docs/mona-lisa.avif)](docs/mona-lisa.avif?raw=true)

A script painted this Mona Lisa with about 413,000 strokes of the app's own brushes, after a scan of Leonardo's painting. Here are
[the whole portrait](docs/portrait.jpg) and [the film as a file](docs/mona-lisa.mp4?raw=true). [The first trailer](docs/trailer.mp4) shows how a
burning hillside is painted.

- **Brushes:** 102 of them in eleven sets, from 1 to 500 pixels wide: for inking, sketching, painting, wet paint, spraying and effects, and
  metal, stone, grass and leaves with their own light and shade. They follow the pressure and the tilt of a pen, many make up a pressure from the
  speed of a mouse, and all smooth the way of the hand as much as you like.
- **Brushes of your own:** a library to sort them, and a studio with about a hundred settings and a pad that shows at once what each one does.
  Brushes of Procreate, Photoshop and GIMP can be imported.
- **Layers** with opacity, Normal and Multiply, alpha lock and clipping masks.
- **Areas:** draw around something, and paint only goes in there. What is inside can be moved, resized and turned.
- **Shapes and fill:** lines, rectangles, ellipses and triangles that can still be changed, a stroke that turns into a clean shape, and a fill
  that does not leak through small gaps.
- **Reference images** beside, behind or above the drawing. They are never part of the exported picture.
- **Nothing gets lost:** what was not saved comes back after a crash.

Brushfire is young (version 0.2). It runs on Wayland and X11.

## Get it

Download the file that ends with `.AppImage` from [the latest release](https://github.com/DustyPolk/brushfire/releases/latest). It runs on Debian 12,
Ubuntu 24.04, Fedora and what is newer. Make it executable, and start it:

    chmod +x Brushfire-*.AppImage
    ./Brushfire-*.AppImage [FILE...]

It needs a processor with AVX2 (most since 2013), and `zenity` to pick files.

## Build it yourself

That takes GCC or Clang with C++20, CMake 3.25, Ninja, SDL 3.4, libpng, libwebp, zlib and zstd. Without the AppImage, the letters come from Noto Sans
or another usual font. On Arch Linux:

    sudo pacman -S --needed base-devel cmake ninja sdl3 libpng libwebp zlib zstd zenity noto-fonts

Then:

    cmake --preset release
    cmake --build --preset release
    build/release/brushfire [FILE...]

A file can be a drawing, or one with brushes, which are put into the library.

## Brushes

![The studio with a flat oil brush. Its strokes go over bands of color and take some of it along](docs/studio.webp)

Shift + `B` opens the library. A click takes a brush, and a double click opens it in the studio. To make one of your own:

1. Click **New brush** in the library. The studio opens with a round brush.
2. Choose a section on the left, and move its sliders. The strokes on the pad change with them, and you can paint on it yourself. Hold **Before** to
   see what they were like. The line below the settings says what the one under the pointer does. The wheel scrolls the settings, and with Ctrl it
   moves the slider under the pointer.
3. For another tip, choose **Shape** and click the picture of the tip. It can come from the list, from a picture file, or from what is painted on
   the marked layer. A tip that shows something, like a leaf, needs more **Spacing** in the section **Stroke**, about 100 %.
4. Click the name at the top to change it, and then **Done**. The brush is in the library and in your hand.

**Reset** in the studio sets all settings back to how the brush came. **Bring back the app's brushes** in the library returns those that you deleted.

To bring in brushes, click **Import** in the library, or drop the files on the window: `.firebrush` files of this app, `.brush` and `.brushset` of
Procreate, `.abr` of Photoshop, `.gbr` and `.gih` of GIMP. Brushes of other programs paint much like there, but not the same, and the app says what it
had to leave out. A picture that is dropped on the library becomes a brush as well.

A mouse has no pressure, but a brush can make one up from its speed: slow strokes press hard, and fast ones lightly. That is **From a mouse** in the
section **Pen** of the studio. Most brushes that go by the pressure have it on. The first six do not.

A brush can also vary between two colors. That is **Second color** in the section **Color dynamics**. To choose the second one, press `X`, take a
color, and press `X` again.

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
| Space or the middle button | move the view; the wheel zooms |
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
window. `src/drive` runs the app by a script, without a screen: see `scripts/`. `src/bench` tells how long the engine takes for stamps and tiles, and
`tools/pace.cpp` how long for a picture with each brush.

- `docs/spec.md` says in full how the app works, and `NOTES.md` where it does something else by now.
- `docs/brush-suite.md` says what a brush is made of, what each setting does, and how the library, the studio and the files of brushes work.
- `docs/brushes.md` explains the round tip and the first six brushes.
- `PROGRESS.md` tells what was checked and how, and what is open.
- `tools/portrait.py` paints and films the trailer above, and `tools/trailer.py` the first one. The model for the portrait was made from a scan of
  the painting by Leonardo da Vinci, which is in the public domain.
- `packaging/appimage.sh` makes an AppImage, which is one file that runs on Debian 12, Ubuntu 24.04 and what is newer. It says how to start it.

GitHub runs all tests for every push. For a release, set the version in `CMakeLists.txt` and push a tag with the same one, like `v0.1.0`. GitHub
tests it once more, makes the AppImage, and leaves a draft of the release for you to try and to publish. Or make the release on GitHub's website, with
a new tag like that. The AppImage is added to it about 15 minutes later.

## License

Copyright (C) 2026 DustyPolk

Brushfire is free software under the GNU General Public License, version 3. See `LICENSE`. It comes without any warranty.

The folders in `third_party/` hold work of other people under licenses of their own, which are beside it. `third_party/VERSIONS.md` lists them.
