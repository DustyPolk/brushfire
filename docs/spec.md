# Bloodraw in C++: the full specification

> Brushfire was first called Bloodraw, a small app written in the Blood language. This is the specification of that app, from which it was
> built again in C++. "The present app" is the one in Blood, and names are as they were then. Brushfire has gone on since: `NOTES.md` says where
> it does something else, and `docs/brushes.md` takes the place of section 7.

This document says everything needed to build Bloodraw again in C++ without reading its Blood source. It was written from the source at commit `1a93e94` (version 0.1.0). Where it gives a number, a text or a formula, that is what the present app uses.

Words used here:

- **Must** means that files, pixels or habits of the user depend on it.
- **Choice** means that the C++ version is free to do it another way. The way given is the one this document assumes.
- **px** is a pixel of the window, **unit** is a point on a panel (`px = unit * scale`), and **place** is a pixel of the canvas. At 100% zoom, one place is one px.

## Contents

1. What the app is
2. Tools, libraries and build
3. Modules
4. Numbers
5. Canvas: tiles and layers' pixels
6. Camera
7. Brushes and strokes
8. Drawing, layers and undo
9. Poses and shapes
10. Recognizing a drawn shape
11. Fill
12. Pieces: select and move
13. Reference images
14. The file format
15. Export
16. Rescue copies
17. Colors, text, icons and boards
18. Panels
19. What the app does
20. Drawing the window
21. Mouse, pen and keys
22. Main loop, file picker and clipboard
23. The script driver
24. Tests and reference numbers
25. Order of work
26. Risks and open choices

---

## 1. What the app is

Bloodraw is a small painting app for the Linux desktop: one window, an endless canvas, six brushes, layers, and reference images to draw from. It is meant to stay simple while the brushes, the pen and the layers work as an artist expects.

### 1.1 What it can do

| Area | Features |
| --- | --- |
| Painting | Ink, Pencil, Marker, Airbrush, Eraser and Blend; size 1 to 500, opacity, smoothing; pressure and tilt of a pen, speed of a mouse |
| Shapes | line, rectangle, ellipse, triangle; `S` turns the last hand-drawn stroke into a clean shape; handles to change them |
| Fill | fills a place closed off by lines on any layer, also when the lines have small gaps |
| Select | a lasso takes up a part of a layer to move, resize, turn or delete |
| Layers | show, lock transparency, opacity, Normal or Multiply, rename, reorder, merge down |
| References | pictures beside the drawing, behind or above it, never part of the exported picture |
| View | pan, zoom 5% to 3200%, turn, mirror |
| Files | own format `.bloodraw`, export to PNG, copies that bring back unsaved work after a crash |
| Undo | every change, with a limit on memory and not on count |

### 1.2 What must stay the same

1. **Files.** The C++ app opens every `.bloodraw` file of versions 1 to 4, and the present app opens what the C++ app writes. Section 14 is exact.
2. **Pixels.** The same events give the same pixels. This is possible: a trial port of the brush engine (section 7) gave the same bytes as the present app for all 15 strokes of section 24.2, with GCC 16 and Clang 23, as long as the compiler does not fuse multiply and add (section 4).
3. **Habits.** Keys, handles, messages and the place of things on the panels (sections 18 and 19).
4. **Safety of the drawing.** A file is replaced in one step or not at all, unsaved work survives a crash, and opening a damaged file never harms the open drawing.
5. **Speed.** The goals of section 1.4.

### 1.3 Left out on purpose

An "add" layer mode, selections that limit painting, copying and pasting paint, mirroring a selected piece, a setting for the size of gaps, text, and several drawings in one window. None of them is needed for a first C++ version.

### 1.4 Speed goals

Measured with the present app at 2560×1440 on a Core i7-12700KF, in milliseconds a picture. The goal is to be no slower.

| What | Mean | Longest |
| --- | --- | --- |
| Ink stroke | 0.21 | 6.6 |
| Airbrush | 0.30 | 2.5 |
| Painting in a turned view | 0.21 | 2.5 |
| Turning the view | 1.6 | 1.8 |
| Blend, 500 px wide | 1.8 | 3.9 |
| Blend, 500 px wide, fast | 4.4 | 7.0 |
| Moving a piece of 2000×2000 | 4.4 | 11.6 |
| Resizing that piece | 5.4 | 8.6 |
| Turning that piece | 7.1 | 23 |

A fill of a large place takes 29 ms, and finding out that a place is open takes 19 ms. A picture has 16 ms at 60 Hz. The only one over that is the last, sharp picture after a big piece was turned.

---

## 2. Tools, libraries and build

All of this is **choice**, except that the results must be the same.

| Need | Assumed here | Notes |
| --- | --- | --- |
| Language | C++20 | needs `std::span`, `std::lerp`, `std::optional`, designated initializers |
| Build | CMake 3.25 or newer | |
| Window, input, drawing | SDL 3.4 or newer | the present app runs with 3.4.22 |
| Tile compression | libzstd | one-shot calls with a reused context |
| Reading images | stb_image for PNG, JPEG, GIF, BMP and PPM, libwebp for WebP, `qoi.h` for QOI | stb_image reads neither WebP nor QOI |
| Writing PNG | libpng | 8-bit RGBA or RGB |
| Icons, boxes, text outlines | PlutoVG (1.3) | has an SVG path parser, strokes with round caps, fills, and TrueType outlines |
| Tests | doctest or Catch2 | |
| File picker | the program `zenity` | section 22.3 says why not SDL's own dialog |

PlutoVG keeps pixels as premultiplied `0xAARRGGBB`. The canvas and the rest of this document use `0xAABBGGRR`. Upload its surfaces as `SDL_PIXELFORMAT_ARGB8888`, or swap red and blue once per board.

```cmake
cmake_minimum_required(VERSION 3.25)
project(bloodraw VERSION 0.1.0 LANGUAGES CXX C)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SDL3 3.4 REQUIRED CONFIG)
find_package(PkgConfig REQUIRED)
pkg_check_modules(ZSTD REQUIRED IMPORTED_TARGET libzstd)
pkg_check_modules(PNG  REQUIRED IMPORTED_TARGET libpng)
pkg_check_modules(WEBP REQUIRED IMPORTED_TARGET libwebp)

add_library(paint STATIC ...)                 # no dependency at all
target_compile_options(paint PRIVATE -O3 -march=x86-64-v3 -ffp-contract=off)
add_library(look  STATIC ...)                 # plutovg
add_library(files STATIC ...)                 # paint, zstd, png, webp, stb, qoi
add_library(shell STATIC ...)                 # paint, look, files, SDL3
add_executable(bloodraw src/app/main.cpp)     # shell
add_executable(drive    src/drive/main.cpp)   # shell
```

The flag `-ffp-contract=off` is a **must** for `paint`. Never use `-ffast-math` there.

---

## 3. Modules

Each folder may only use the ones named beside it.

| Folder | Holds | May use |
| --- | --- | --- |
| `src/paint` | tiles, camera, brushes, strokes, shapes, fill, pieces, layers, undo | the standard library only |
| `src/look` | colors, font, icons, boards (pixel pictures of panels) | the standard library, PlutoVG |
| `src/files` | the file format, export, reading images, rescue copies | `paint`, zstd, image libraries |
| `src/app` | app state, panels, input, window, main loop | all of the above, SDL |
| `src/drive` | the script driver | `app` |

Three rules keep it testable:

1. **`paint` knows no window, no file and no clock.** Every time comes in as a number of nanoseconds. Every size in px comes in with a zoom.
2. **`App` (section 19) knows no SDL.** It takes presses, moves and keys, and it answers with a state to draw and with wishes such as "pick a file". So all behavior is tested without a screen.
3. **Only the window code calls SDL**, and only from the main thread.

| Present file | C++ file | Section |
| --- | --- | --- |
| `paint/sheet`, `layer`, `cover` | `sheet`, `layer`, `cover` | 5, 7 |
| `paint/camera` | `camera` | 6 |
| `paint/brush`, `stroke`, `smear` | `brush`, `stroke`, `smear` | 7 |
| `paint/drawing`, `history`, `tries` | the same | 8 |
| `paint/pose`, `shape` | the same | 9 |
| `paint/guess` | `guess` | 10 |
| `paint/bits`, `fill` | the same | 11 |
| `paint/lift` | `lift` | 12 |
| `paint/reference` | `reference` | 13 |
| `files/files` | `format`, `picture`, `images` | 13 to 15 |
| `files/rescue` | `rescue` | 16 |
| `look/color`, `font`, `icons`, `board` | the same | 17 |
| `bloodraw/panels`, `faces` | the same | 18 |
| `bloodraw/app` | `app` | 19 |
| `bloodraw/view`, `line` | the same | 20 |
| `bloodraw/input` | `input` | 21 |
| `bloodraw/main`, `desk` | the same | 22 |
| `drive/main` | the same | 23 |

---

## 4. Numbers

To get the same pixels, these rules are a **must** in `paint`:

- Places on the canvas are `double`. Coverage, radius, strength, pressure and tilt are `float`. Do not raise a `float` formula to `double`, or the other way round.
- No fused multiply-add: `-ffp-contract=off`. In the trial port, leaving the flag out on a machine with FMA changed the paper grain in the last bit. Plain x86-64 without FMA was the same either way.
- `float` or `double` to an unsigned number cuts off toward zero. Negative values and NaN become 0, too large ones the largest value. In C++ such a conversion is undefined, so clamp first.
- `round` goes to the nearest whole number, with halves away from zero, like `std::round`.
- Hashes and noise use `uint32_t`, which wraps around.
- `>>` on a negative tile number is an arithmetic shift (rounds down). C++20 guarantees this.

Helpers used in the formulas:

```cpp
// port: math
double smoothstep(double a, double b, double x) {
    if (x <= a) return 0;
    if (x >= b) return 1;
    double t = (x - a) / (b - a);
    return t * t * (3 - 2 * t);
}
double lerp(double a, double b, double t) { return std::lerp(a, b, t); }
float  lerp(float a, float b, float t) { return float(std::lerp(double(a), double(b), double(t))); }
template <class T> T clamp(T x, T lo, T hi) { return x < lo ? lo : x > hi ? hi : x; }
```

Code blocks in this document that start with `// port` are complete C++. Taken together they were compiled and gave the reference numbers of section 24.2. Other blocks only show the shape of a thing.

---

## 5. Canvas: tiles and layers' pixels

### 5.1 Pixels

A pixel is a `uint32_t` of premultiplied sRGB, `0xAABBGGRR`: red in the lowest byte, alpha in the highest. In memory on a little-endian machine that is R, G, B, A. All blending is done on these sRGB values as they are, with no conversion to linear light.

A color that the user chose is `0xBBGGRR` without alpha in the engine, and `0xRRGGBB` in the interface (section 17). Swap the bytes at the border.

### 5.2 Tiles

The canvas has no edges. It is cut into tiles of 256×256 pixels, and only tiles with something on them exist.

```cpp
constexpr int SIDE = 256, AREA = SIDE * SIDE, LEVELS = 6;

struct Key { int32_t x, y; };                     // column and row; x >> 8 and y >> 8 of a pixel
using Pixels = std::vector<uint32_t>;             // AREA pixels, row by row, or empty for "no tile"
struct Tile { Pixels pixels; uint64_t rev; };     // rev is new whenever the pixels change
struct Old  { Key key; Pixels pixels; };          // what a tile held, to put it back
struct Area { int64_t x0, y0, x1, y1; };          // half open: up to but not including x1, y1

class Sheet {
public:
    const Tile* tile(int level, Key) const;       // nullptr where nothing is painted
    uint32_t pixel(int64_t x, int64_t y) const;   // level 0
    void edit(Key, auto&& change);                // makes the tile if there is none, calls change(uint32_t*)
    Pixels exchange(Key, Pixels);                 // puts other pixels there, gives the old ones; empty removes the tile
    void refresh(int level, Key);                 // brings a tile of a smaller copy up to date
    std::optional<Area> bounds() const;           // smallest area with every pixel that is not 0
    size_t weight() const;                        // tiles of all levels together
    // keys of level 0
private:
    std::unordered_map<Key, Tile> levels[LEVELS];
    std::unordered_set<Key> stale[LEVELS];
    uint64_t clock = 0;                           // the next rev is ++clock
};
```

Rules:

- Erasing, blending, merging, lifting and clearing **must** remove a tile whose pixels all became 0. Other strokes and reading a file do not look for such tiles, so there can be a few.
- Each change of a tile takes a new `rev` from one clock for the whole sheet, so a cache can compare a single number.

### 5.3 Smaller copies

Level 0 is the canvas. Level `n` shows it at `1/2^n` of its size, down to 1/32. They are made only when they are looked at.

- **Mark.** When the tile `k` of level 0 changes: for levels 1 to 5, `k = {k.x >> 1, k.y >> 1}`, add `k` to `stale[level]`, and stop as soon as it was there already.
- **Refresh.** `refresh(level, k)` does nothing at level 0 or if `k` is not stale. Else it takes `k` off the list, refreshes the four tiles `{2k.x + right, 2k.y + down}` of the level below first, and draws each at half its size into its quarter. A quarter without a tile is 0. If none of the four exists, the tile is removed.
- **Shrink.** Each pixel is the mean of four, for each channel: `(a + b + c + d + 2) >> 2`. Do red and blue at once with the mask `0x00FF00FF`, and green and alpha the same way after `>> 8`.

### 5.4 Pixels on paper, and without it

```cpp
// port: paper
uint32_t on_paper(uint32_t p) {                    // over white, opaque
    uint32_t left = 255 - (p >> 24);
    return 0xff000000u | ((p & 0x00ffffffu) + left * 0x00010101u);
}
uint32_t straight(uint32_t p) {                    // premultiplied to straight alpha
    uint32_t a = p >> 24;
    if (a == 0 || a == 255) return p;
    uint32_t out = a << 24;
    for (int s : {0, 8, 16}) out |= std::min((((p >> s) & 255) * 255 + a / 2) / a, 255u) << s;
    return out;
}
```

### 5.5 Layers over each other

```cpp
enum class Mix { Normal, Multiply };
struct Layer {
    uint64_t id;            // kept as long as the drawing is open, wherever the layer goes
    std::string name;
    float opacity = 1;      // 0..1
    bool shown = true, locked = false;
    Mix mix = Mix::Normal;
    Sheet sheet;
    bool shows() const { return shown && opacity > 0; }
};
```

One formula is used everywhere: for tiles, for one pixel, for merging and for export. `opacity` weakens the top pixel, alpha and all.

```cpp
// port: over
static float channel(uint32_t p, int shift) { return float((p >> shift) & 255); }
static uint32_t whole(float r, float g, float b, float a) {
    return uint32_t(r + 0.5f) | uint32_t(g + 0.5f) << 8 | uint32_t(b + 0.5f) << 16 | uint32_t(a + 0.5f) << 24;
}
uint32_t over(uint32_t low, uint32_t top, float opacity, bool multiply) {
    const float part = 1.0f / 255.0f;
    float t[4], l[4], o[4];
    for (int i = 0; i < 4; i++) { t[i] = channel(top, i * 8) * opacity; l[i] = channel(low, i * 8); }
    float left = 1.0f - t[3] * part, bare = 1.0f - l[3] * part;
    for (int i = 0; i < 3; i++)
        o[i] = multiply ? t[i] * bare + l[i] * left + t[i] * l[i] * part : t[i] + l[i] * left;
    o[3] = t[3] + l[3] * left;
    return whole(o[0], o[1], o[2], o[3]);
}
```

- `lay(to, top, opacity, mix)` does this for a whole tile.
- `fade(to, opacity)` multiplies all four channels and rounds with `whole`.
- All layers together start from 0 (nothing) and go from the lowest to the topmost, one after another, rounded each time.

---

## 6. Camera

```cpp
struct Camera {
    double x = 0, y = 0;    // the place in the window's top left corner
    double zoom = 1;        // px a place takes up; 0.05 to 32
    double turn = 0;        // radians clockwise on the screen, within half a turn each way
    bool flipped = false;   // mirrored left to right, before it is turned
};
```

`rotate(v, a)` is `{v.x cos a - v.y sin a, v.x sin a + v.y cos a}`.

| Function | Rule |
| --- | --- |
| `way(dx, dy)` | `v = rotate({dx, dy}, -turn)`; if flipped `v.x = -v.x`; result `v / zoom` |
| `to_canvas(x, y)` | `{this.x, this.y} + way(x, y)` |
| `to_window(x, y)` | `rotate({flipped ? this.x - x : x - this.x, y - this.y}, turn) * zoom` |
| `put(x, y, px, py)` | moves so that the window pixel shows the place: `{px, py} - way(x, y)`, each clamped to ±1e10 |
| `pan(dx, dy)` | `put(dx, dy, this.x, this.y)` |
| `zoom_to(x, y, z)` | keeps the place under `(x, y)`; `z` is clamped to 0.05..32 |
| `turn_to(x, y, t)` | the same with a turn; `t -= round(t / 2π) * 2π` |
| `turn_on(x, y, steps)` | `turn_to` the nearest multiple of 15° to `turn + steps * 15°` |
| `flip(x, y)` | `flipped = !flipped; turn = -turn`, and keeps the place under `(x, y)` |
| `is_upright()` | `turn == 0 && !flipped` |
| `lean()` | how far a thing on the canvas must be turned to look upright: `flipped ? turn : -turn` |
| `upright(w, h)` | the same zoom without turn and mirror, with the same place in the middle of a `w`×`h` window. An upright camera stays exactly as it is |
| `level()` | the smaller copy to draw: `for (level = 0, z = zoom; z <= 0.5 && level < 5; level++) z *= 2` |

`fit_of(area, w, h)` shows a whole area in the middle of the window: `zoom = clamp(min(0.9 w / aw, 0.9 h / ah, 1), 0.05, 32)`, `x = x0 + aw/2 - w/2/zoom`, `y = y0 + ah/2 - h/2/zoom`. For an empty area or window it is `Camera{}`.

---

## 7. Brushes and strokes

### 7.1 The brushes

```cpp
// port: brushes
enum class Tool { Ink, Pencil, Marker, Air, Eraser, Blend };   // in the order of the panel and of keys 1 to 6
struct Brush { Tool tool = Tool::Ink; float size = 8, opacity = 1, smooth = 0; };  // size 1..500 places wide

struct Feel {              // what a tool is like; not for the user to change
    float width = 0;       // how much of the width follows the pressure
    float strength = 0;    // how much of the strength follows the pressure
    float soft = 0;        // how much of the radius fades out at the edge
    bool  grain = false;   // feels the paper
    bool  piles = false;   // goes on in puffs that add up (airbrush)
    bool  blends = false;  // moves paint instead of adding it
    float side = 1;        // how many times wider with its side
    float fades = 0;       // how much weaker with its side
    float mouse = 1;       // the pressure of a mouse
    bool  even = false;    // a mouse presses the same at any speed
};
Feel feel_of(Tool t) {
    switch (t) {
        case Tool::Ink:    return {.width = 0.85f};
        case Tool::Pencil: return {.width = 0.3f, .strength = 0.75f, .soft = 0.7f, .grain = true,
                                   .side = 7, .fades = 0.55f, .mouse = 0.6f};
        case Tool::Marker: return {.even = true};
        case Tool::Air:    return {.strength = 0.9f, .piles = true, .mouse = 0.8f, .even = true};
        case Tool::Eraser: return {.width = 0.6f, .even = true};
        case Tool::Blend:  return {.strength = 0.7f, .blends = true, .even = true};
    }
    return {};
}
float side_at(float tilt) { return float(smoothstep(30, 60, tilt)); }        // degrees from upright
float widened(const Feel& f, float radius, float tilt) {
    return std::min(radius * (1.0f + (f.side - 1.0f) * side_at(tilt)), 250.0f);
}
```

What each tool starts with:

| Tool | Name shown | Size | Opacity | Smoothing | Takes a color |
| --- | --- | --- | --- | --- | --- |
| Ink | Ink | 8 | 1 | 0.25 | yes |
| Pencil | Pencil | 5 | 0.9 | 0 | yes |
| Marker | Marker | 40 | 0.45 | 0 | yes |
| Air | Airbrush | 160 | 0.7 | 0 | yes |
| Eraser | Eraser | 40 | 1 | 0 | no |
| Blend | Blend | 60 | 0.6 | 0 | no |

`reach(brush, tilt) = widened(feel, size * 0.5, tilt)` is the radius under full pressure. The ring around the pointer shows it.

### 7.2 The paper

One height map of 256×256, from 0 to 1, made once at the start. Every tile uses the same one, and its edges meet.

```cpp
// port: paper grain
static float ease(float t) { return t * t * (3.0f - 2.0f * t); }
static float height(uint32_t x, uint32_t y, uint32_t seed) {
    uint32_t h = x * 0x9e3779b1u + y * 0x85ebca77u + seed * 0xc2b2ae3du;
    h = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h = (h ^ (h >> 12)) * 0x297a2d39u;
    return float((h ^ (h >> 15)) >> 8) / 16777216.0f;
}
static std::vector<float> noise(uint32_t cells, uint32_t seed) {   // `cells` hills across a tile
    std::vector<float> out;
    float step = float(cells) / 256.0f;
    for (int y = 0; y < SIDE; y++) {
        float fy = float(y) * step; uint32_t cy = uint32_t(fy); float ty = ease(fy - float(cy));
        for (int x = 0; x < SIDE; x++) {
            float fx = float(x) * step; uint32_t cx = uint32_t(fx); float tx = ease(fx - float(cx));
            uint32_t right = (cx + 1) % cells, down = (cy + 1) % cells;
            float top = lerp(height(cx, cy, seed), height(right, cy, seed), tx);
            float low = lerp(height(cx, down, seed), height(right, down, seed), tx);
            out.push_back(lerp(top, low, ty));
        }
    }
    return out;
}
std::vector<float> make_grain() {
    auto fine = noise(256, 11), mid = noise(128, 23), rough = noise(32, 47);
    std::vector<float> out;
    float low = 1, high = 0;
    for (int i = 0; i < AREA; i++) {
        float v = fine[i] * 0.5f + mid[i] * 0.38f + rough[i] * 0.12f;
        low = std::min(low, v); high = std::max(high, v);
        out.push_back(v);
    }
    for (float& v : out) v = (v - low) / (high - low);
    return out;
}
```

### 7.3 How a stroke paints

A stroke does not paint over what it painted itself. For each tile it touches it keeps

- `before`, the pixels from before the stroke,
- `amount`, how much of each pixel the stroke covers, 0 to 1,
- `hit`, the box of all pixels it covers, and `dirty`, the box of those to paint again.

The tile is always made from `before` and `amount`. So a see-through marker gets no darker where a stroke crosses itself, only where a second stroke crosses it.

The present loops go through eight pixels at a time, starting at `x0 & 0xf8`. That matters only for `smear`: it starts at the left edge of the circle in each row, takes eights from there, and does the last ones singly with the terms in another order. The code in 7.4 does the same.

```cpp
// port: coverage
struct Patch { int x0, y0, x1, y1; bool operator==(const Patch&) const = default; };
constexpr Patch NOTHING{256, 256, 0, 0}, ALL{0, 0, 256, 256};
static Patch joined(Patch a, Patch b) {
    return {std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1)};
}
struct Spot { float x, y, radius, strength; };     // a place on a tile

// A line from p to q, round at both ends. The stronger of old and new stays. `grain` is null for smooth tools.
static bool cover_line(float* amount, Patch on, Spot p, Spot q, float soft, const float* grain) {
    float dx = q.x - p.x, dy = q.y - p.y, len2 = dx * dx + dy * dy, along = len2 > 0 ? 1.0f / len2 : 0.0f, most = 0;
    for (int y = on.y0; y < on.y1; y++) {
        float uy = float(y) + 0.5f - p.y;
        for (int x8 = on.x0 & 0xf8; x8 < on.x1; x8 += 8) for (int k = 0; k < 8; k++) {
            int at = y * SIDE + x8 + k;
            float ux = (float(x8) - p.x) + (float(k) + 0.5f);
            float t = clamp((ux * dx + uy * dy) * along, 0.0f, 1.0f);
            float ex = ux - t * dx, ey = uy - t * dy, off = std::sqrt(ex * ex + ey * ey);
            float radius = p.radius + t * (q.radius - p.radius);
            float fade = std::max(radius * soft, 1.0f);
            float c = clamp((radius + 0.5f - off) / fade, 0.0f, 1.0f);
            if (soft > 0) c = c * c * (3.0f - 2.0f * c);
            c = c * (p.strength + t * (q.strength - p.strength));
            if (grain) {                           // a light hand reaches only the hills of the paper
                float depth = 1.0f - grain[at];
                float g = clamp((c * 1.45f - depth) * 2.6f, 0.0f, 1.0f);
                c = g * (0.3f + 0.7f * std::min(c, 1.0f));
            }
            most = std::max(most, c);
            amount[at] = std::max(amount[at], c);
        }
    }
    return most > 0;
}
// One puff of the airbrush. Puffs add up.
static bool cover_puff(float* amount, Patch on, Spot p) {
    float tight = 1.0f / (p.radius * p.radius), most = 0;
    for (int y = on.y0; y < on.y1; y++) {
        float uy = float(y) + 0.5f - p.y;
        for (int x8 = on.x0 & 0xf8; x8 < on.x1; x8 += 8) for (int k = 0; k < 8; k++) {
            int at = y * SIDE + x8 + k;
            float ux = (float(x8) - p.x) + (float(k) + 0.5f);
            float near = std::max(1.0f - (ux * ux + uy * uy) * tight, 0.0f), c = near * near * p.strength;
            most = std::max(most, c);
            amount[at] = amount[at] + (1.0f - amount[at]) * c;
        }
    }
    return most > 0;
}
// Paints a patch. `before` is empty if there was no tile. `paint` 0 rubs out. A locked layer `keeps` its alpha.
static void blend(uint32_t* to, const Pixels& before, const float* amount, Patch on, uint32_t paint, float opacity, bool keeps) {
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < ((on.x1 + 7) & ~7); x++) {
        int at = y * SIDE + x;
        uint32_t old = before.empty() ? 0 : before[at], out = 0;
        float k = amount[at] * opacity;
        float share = (keeps ? 0.0f : 1.0f) + channel(old, 24) * (keeps ? 1.0f / 255.0f : 0.0f);
        for (int s = 0; s < 32; s += 8) {
            float c = channel(old, s);
            out |= uint32_t(c + (channel(paint, s) * share - c) * k + 0.5f) << s;
        }
        to[at] = out;
    }
}
```

### 7.4 The loops of the blending brush

A tile that is blended has a finer copy, `fine`: 4 × 65,536 floats from 0 to 255, first all red, then all green, blue and alpha. Rounding after every dab would make long strokes muddy.

```cpp
// port: smear
static void refine(float* fine, const Pixels& from, Patch on) {
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < ((on.x1 + 7) & ~7); x++) {
        int at = y * SIDE + x;
        uint32_t p = from.empty() ? 0 : from[at];
        for (int i = 0; i < 4; i++) fine[at + i * AREA] = channel(p, i * 8);
    }
}
static void coarsen(uint32_t* to, const float* fine, const Pixels& before, Patch on, bool keeps) {
    if (keeps && before.empty()) return;
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < ((on.x1 + 7) & ~7); x++) {
        int at = y * SIDE + x;
        float r = fine[at], g = fine[at + AREA], b = fine[at + 2 * AREA], a = fine[at + 3 * AREA];
        if (keeps) {
            float was = channel(before[at], 24), k = was / std::max(a, 1.0e-6f);
            to[at] = whole(r * k, g * k, b * k, was);
        } else to[at] = whole(r, g, b, a);
    }
}
// One dab. `carried` is a square of side * side pixels, planar as well, with its corner at (cx, cy) on the tile.
static void smear(float* fine, float* carried, Patch on, int64_t cx, int64_t cy, int64_t side, Spot p, float keep, float lay) {
    const int64_t all = side * side;
    const float tight = 1.0f / (p.radius * p.radius);
    for (int y = on.y0; y < on.y1; y++) {
        float uy = float(y) + 0.5f - p.y, room = p.radius * p.radius - uy * uy;
        if (room <= 0) continue;
        float half = std::sqrt(room);
        int x = std::max(on.x0, int(std::max(std::floor(p.x - half), 0.0f)));
        int end = std::min(on.x1, int(std::max(std::ceil(p.x + half), 0.0f)));
        int64_t shift = (int64_t(y) - cy) * side - cx;
        while (x < end) {
            const bool eight = x + 8 <= end;       // the last few pixels go one by one
            const int first = x, n = eight ? 8 : 1;
            for (int k = 0; k < n; k++, x++) {
                float ux = eight ? (float(first) - p.x) + (float(k) + 0.5f) : float(x) + 0.5f - p.x;
                float near = std::max(1.0f - (ux * ux + uy * uy) * tight, 0.0f);
                float much = near * near * lay;
                int at = y * SIDE + x;
                for (int i = 0; i < 4; i++) {
                    float& c = carried[x + shift + i * all];
                    float& f = fine[at + i * AREA];
                    float old = f, paint = old + (c - old) * keep;
                    c = paint;                     // what it passes mixes into what it carries
                    f = eight ? old + (paint - old) * much : old + (paint - old) * near * near * lay;
                }
            }
        }
    }
}
```

### 7.5 From the hand to the line

```cpp
// port: stroke types
struct Touch {
    double x, y;                      // place on the canvas
    std::optional<float> pressure;    // 0..1; none for a mouse
    float tilt = 0;                   // degrees from upright; 0 if unknown
    uint64_t at_ns;
};
struct Held  { float pressure, tilt = 0; };
struct Point { double x, y; };
struct Node  { double x, y; float radius, strength; };
struct Link  { double x, y; float pressure, tilt; };
struct Trail { double px, ms, rest_ms; };
struct Cover {
    std::vector<float> amount, fine;  // one of the two: fine for Blend, amount for the others
    Pixels before;                    // empty if there was no tile
    Patch dirty = NOTHING, hit = NOTHING;
    void add(Patch p) { dirty = joined(dirty, p); hit = joined(hit, p); }
};
```

How it works, in words:

1. **The hand is followed through a chain.** With smoothing there are three links, without it one. The first goes toward the hand, each other one toward the link before it, and the last is the tip of the brush. This takes the shake out of a line without cutting its corners much.
2. **How far the tip trails** is given in px of the screen, in ms of hand movement and in ms of rest. So the feel is the same at any zoom.
3. **A mouse has pressure from its speed**: slow is full, a flick is little (only for tools that are not `even`). Its line starts thin and fills out.
4. **The line is a chain of quadratic curves** from the middle of one step to the middle of the next, with the place between them as the control point.
5. **Ink, pencil, marker and eraser** cover the lines between places on the curve. **Airbrush and blend** put dabs along it at even steps.

```cpp
// port: stroke
struct Stroke {
    Brush brush; Feel feel;
    uint32_t paint;                   // 0 rubs out
    bool keeps;                       // the layer is locked
    double zoom;
    std::map<Key, Cover> covers;
    Touch hand; float pressure, tilt; std::vector<Link> links; Trail trail;
    double speed = 0;                 // px a millisecond
    uint64_t at_ns, puffed_ns;
    Node from, turn;                  // the line is drawn up to `from` and bends toward `turn`
    double gone = 0;                  // way since the last dab
    bool moved = false, loaded = false;
    std::vector<Link> trace;          // where the tip has been
    std::vector<float> carried;
    const std::vector<float>& grain;
    Sheet& sheet;

    bool dabs() const { return feel.piles || feel.blends; }

    Stroke(Brush b, uint32_t color, bool locked, double zoom, Touch t, const std::vector<float>& grain, Sheet& sheet)
        : brush(b), feel(feel_of(b.tool)), keeps(locked), zoom(zoom), hand(t), grain(grain), sheet(sheet) {
        paint = b.tool == Tool::Eraser ? 0 : color | 0xff000000u;
        pressure = t.pressure ? *t.pressure : feel.even ? feel.mouse : feel.mouse * 0.25f;
        tilt = t.tilt;
        Link l{t.x, t.y, pressure, tilt};
        links.assign(b.smooth > 0 ? 3 : 1, l);
        trace = {l};
        Trail least = t.pressure ? Trail{0.8, 3, 16} : Trail{3, 7, 16};
        double s = clamp(double(b.smooth), 0.0, 1.0), more = s * std::sqrt(s);
        trail = {least.px + 117 * more, least.ms + 53 * more, least.rest_ms + 234 * s};
        at_ns = puffed_ns = t.at_ns;
        from = turn = place(l);
        if (dabs()) dab(from, 0); else line(from, from);
    }

    Node place(Link l) const {
        float p = clamp(l.pressure, 0.0f, 1.0f);
        float radius = std::max(widened(feel, brush.size * 0.5f * (1.0f - feel.width + feel.width * p), l.tilt), 0.35f);
        return {l.x, l.y, radius, (1.0f - feel.strength + feel.strength * p) * (1.0f - feel.fades * side_at(l.tilt))};
    }
    double behind() const { return std::hypot(hand.x - links.back().x, hand.y - links.back().y) * zoom; }

    // The hand is at a new place, or presses differently.
    void follow(Touch t) {
        double ms = t.at_ns > at_ns ? double(t.at_ns - at_ns) / 1e6 : 0;
        double far = std::hypot(t.x - hand.x, t.y - hand.y) * zoom, now = std::max(ms, 0.125);
        speed += (far / now - speed) * (1 - std::exp(-now / 25));
        float goal = t.pressure ? *t.pressure
                   : feel.even ? feel.mouse : feel.mouse * float(1 - 0.72 * smoothstep(0.25, 5, speed));
        pressure += (goal - pressure) * float(1 - std::exp(-now / (t.pressure ? 5 : 45)));
        tilt += (t.tilt - tilt) * float(1 - std::exp(-now / 40));
        if (far > 0) moved = true;
        hand = t;
        at_ns = std::max(at_ns, t.at_ns);
        pull(far > 0 ? 1 / (trail.px / far + trail.ms / now) : ms / trail.rest_ms);
        reach();
    }
    void pull(double part) {
        int n = int(links.size());
        double k = 1 - std::exp(-part * n);
        double kp = n == 1 ? 1 : lerp(1.0, k, smoothstep(2, 12, behind()));   // pressure lags less than place
        Link to{hand.x, hand.y, pressure, tilt};
        for (Link& l : links) {
            to = {l.x + (to.x - l.x) * k, l.y + (to.y - l.y) * k,
                  l.pressure + (to.pressure - l.pressure) * float(kp), l.tilt + (to.tilt - l.tilt) * float(kp)};
            l = to;
        }
    }
    void reach() {
        Node n = place(links.back());
        double least = std::max(2 / zoom, double(n.radius) * 0.08);
        if (std::hypot(n.x - turn.x, n.y - turn.y) >= least) {
            Node mid = between(turn, n);
            curve(from, turn, mid);
            from = mid; turn = n;
            trace.push_back(links.back());
        } else if (hand.pressure && !dabs() && (n.radius > turn.radius + 0.2f || n.strength > turn.strength + 0.04f)) {
            line(n, n);                            // a pen pressed harder on the spot
            turn = n;
        }
    }
    // Called for every picture: lets the tip catch up with a hand that rests, and an airbrush go on.
    void rest(uint64_t now) {
        if (now <= at_ns) return;
        Touch t = hand; t.at_ns = now;
        follow(t);
        if (feel.piles && now >= puffed_ns + 16'000'000) puff(place(links.back()));
    }
    // The hand leaves: the line goes on to where it was.
    void lift() {
        if (!moved && !hand.pressure) pressure = feel.mouse;
        while (links.size() > 1 && behind() > 0.5) { pull(0.05); reach(); }
        links.back() = {hand.x, hand.y, pressure, tilt};
        Node n = place(links.back());
        trace.push_back(links.back());
        if (dabs() && !moved) return;
        Node mid = between(turn, n);
        curve(from, turn, mid);
        curve(mid, between(mid, n), n);
        if (!dabs()) line(n, n);
    }

    static Node between(Node a, Node b) {
        return {(a.x + b.x) / 2, (a.y + b.y) / 2, (a.radius + b.radius) / 2, (a.strength + b.strength) / 2};
    }
    // Leaves a toward c and comes into b from there, in straight pieces that stray at most 0.1 places.
    void curve(Node a, Node c, Node b) {
        double bend = std::hypot(a.x - 2 * c.x + b.x, a.y - 2 * c.y + b.y);
        double len = std::hypot(c.x - a.x, c.y - a.y) + std::hypot(b.x - c.x, b.y - c.y);
        double piece = std::max(24.0, double(std::max(a.radius, b.radius)) * 2);
        int n = int(clamp(std::ceil(std::max(std::sqrt(bend / (4 * 0.1)), len / piece)), 1.0, 4096.0));
        Node last = a;
        for (int i = 1; i <= n; i++) {
            double t = double(i) / n, u = 1 - t, wa = u * u, wc = 2 * u * t, wb = t * t;
            Node next{a.x * wa + c.x * wc + b.x * wb, a.y * wa + c.y * wc + b.y * wb,
                      a.radius * float(wa) + c.radius * float(wc) + b.radius * float(wb),
                      a.strength * float(wa) + c.strength * float(wc) + b.strength * float(wb)};
            if (dabs()) spray(last, next); else line(last, next);
            last = next;
        }
    }
    void line(Node a, Node b) {
        each_tile(a, b, [&](Cover& c, Patch on, double ox, double oy) {
            if (cover_line(c.amount.data(), on, local(a, ox, oy), local(b, ox, oy), feel.soft, feel.grain ? grain.data() : nullptr)) c.add(on);
        });
    }
    void spray(Node a, Node b) {
        double len = std::hypot(b.x - a.x, b.y - a.y);
        if (len <= 0) return;
        double gap = std::max(double(a.radius) * (feel.blends ? 0.04 : 0.15), 1.0), at = std::max(gap - gone, 0.0);
        for (; at <= len; at += gap) {
            double t = at / len;
            dab({lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.radius, b.radius, float(t)), lerp(a.strength, b.strength, float(t))}, gap);
        }
        gone = len - (at - gap);
    }
    void dab(Node n, double since) { if (feel.blends) mix(n, since); else puff(n); }
    void puff(Node n) {
        puffed_ns = at_ns;
        each_tile(n, n, [&](Cover& c, Patch on, double ox, double oy) {
            Spot p = local(n, ox, oy);
            p.strength *= 0.075f;
            if (cover_puff(c.amount.data(), on, p)) c.add(on);
        });
    }
    void mix(Node n, double since) {               // `since` is the way from the last dab, 0 for the first
        double size = brush.size, much = double(n.strength) * double(brush.opacity);
        double far = size * 0.22 * much / (1.02 - much);               // how far paint is dragged
        double keep = since == 0 ? 0 : std::exp(-since / far);         // the first dab only picks up
        double lay  = since == 0 ? 0 : std::min(since / (size * 0.15), 1.0);
        int64_t side = int64_t(std::ceil(brush.size)) + 4;
        if (carried.empty()) carried.assign(4 * side * side, 0);
        int64_t x = std::llround(n.x - double(side) / 2), y = std::llround(n.y - double(side) / 2);
        each_tile(n, n, [&](Cover& c, Patch on, double ox, double oy) {
            smear(c.fine.data(), carried.data(), on, x - int64_t(ox), y - int64_t(oy), side, local(n, ox, oy), float(keep), float(lay));
            if (lay > 0) c.add(on);
        });
    }
    static Spot local(Node n, double ox, double oy) { return {float(n.x - ox), float(n.y - oy), n.radius, n.strength}; }

    template <class F> void each_tile(Node a, Node b, F f) {
        double r = double(std::max(a.radius, b.radius)) + 1;
        int64_t x0 = int64_t(std::floor(std::min(a.x, b.x) - r)), y0 = int64_t(std::floor(std::min(a.y, b.y) - r));
        int64_t x1 = int64_t(std::ceil(std::max(a.x, b.x) + r)),  y1 = int64_t(std::ceil(std::max(a.y, b.y) + r));
        for (int64_t ty = y0 >> 8; ty <= (y1 - 1) >> 8; ty++) for (int64_t tx = x0 >> 8; tx <= (x1 - 1) >> 8; tx++) {
            Cover* c = cover({int32_t(tx), int32_t(ty)});
            if (!c) continue;
            int64_t ox = tx * 256, oy = ty * 256;
            Patch on{int(std::max<int64_t>(x0 - ox, 0)), int(std::max<int64_t>(y0 - oy, 0)),
                     int(std::min<int64_t>(x1 - ox, 256)), int(std::min<int64_t>(y1 - oy, 256))};
            f(*c, on, double(ox), double(oy));
        }
    }
    // nullptr if the stroke cannot do anything to the tile.
    Cover* cover(Key k) {
        if (auto it = covers.find(k); it != covers.end()) return &it->second;
        bool rubs = paint == 0;
        if (rubs && keeps) return nullptr;         // nothing is erased on a locked layer
        Cover c;
        if (const Tile* t = sheet.tile(0, k)) c.before = t->pixels;
        if (feel.blends) {
            if (!c.before.empty()) loaded = true;
            if (!loaded) return nullptr;           // it has not come by any paint yet
            c.fine.assign(4 * AREA, 0);
            if (!c.before.empty()) refine(c.fine.data(), c.before, ALL);
        } else {
            if ((rubs || keeps) && c.before.empty()) return nullptr;
            c.amount.assign(AREA, 0);
        }
        return &covers.emplace(k, std::move(c)).first->second;
    }
    // Paints what was covered since the last time. Once for every picture, not for every event.
    void show() {
        for (auto& [k, c] : covers) {
            if (c.dirty == NOTHING) continue;
            sheet.edit(k, [&](uint32_t* px) {
                if (c.fine.empty()) blend(px, c.before, c.amount.data(), c.dirty, paint, brush.opacity, keeps);
                else coarsen(px, c.fine.data(), c.before, c.dirty, keeps);
            });
            c.dirty = NOTHING;
        }
    }
    // Ends the stroke. Gives the tiles as they were, for undo.
    std::vector<Old> finish() {
        show();
        std::vector<Old> old;
        for (auto& [k, c] : covers) {
            if (c.hit == NOTHING) continue;
            const Tile* t = sheet.tile(0, k);
            if (feel.blends && t && t->pixels == c.before) continue;       // mixed with its like
            if ((paint == 0 || feel.blends) && t && is_blank(t->pixels)) sheet.exchange(k, {});
            if (feel.blends && c.before.empty() && !sheet.tile(0, k)) continue;
            old.push_back({k, std::move(c.before)});
        }
        return old;
    }
};
```

`is_blank(pixels)` says whether all of them are 0.

`1.02 - much` in `mix` keeps the brush from carrying paint for ever at full strength.

### 7.6 A stroke along a given way

Shapes (section 9) are painted by a stroke too. It is drawn again from the start whenever a handle is pulled.

- `way()` gives the places of `trace`, and the mean pressure and tilt of all entries of `trace` (added as `float`) as one `Held`.
- `reach_of(held)` is the radius of `place` for that pressure and tilt.
- `redraw(way, held)`:
  1. For every cover: set `amount` to 0 inside `hit` (for Blend: `refine` that patch from `before`), `dirty = joined(dirty, hit)`, `hit = NOTHING`.
  2. `gone = 0`, `carried` empty, `loaded = false`.
  3. `last` is the node of `way[0]` with that pressure and tilt. If the tool dabs: `dab(last, 0)`.
  4. For each further place: `curve(last, between(last, n), n)`, `last = n`. All nodes have the same radius and strength.
  5. `show()`. Then drop every cover whose `hit` is `NOTHING`. If it had no `before`, remove its tile from the sheet.

---

## 8. Drawing, layers and undo

### 8.1 State

```cpp
struct Drawing {
    std::vector<Layer> layers;          // from the lowest up; never empty
    size_t at;                          // the marked layer, the one that is painted on
    std::vector<Reference> references;  // from the lowest up (section 13)
    History history;
    uint64_t next, next_ref;            // ids for the next new layer and reference
    std::optional<Stroke> stroke;       // being made right now
    std::optional<Live>   live;         // a shape that can still be changed
    std::optional<Lifted> lifted;       // a piece that was taken up (section 12)
    std::optional<Last>   last;         // the last stroke, in case S makes a shape of it
    std::vector<float> grain;
};
struct Live {                           // on its layer already, but without an undo step
    Tries<Shape> shape;
    Stroke stroke;
    Held tool;                          // the same all along the shape
    bool stale = true;                  // the layer does not show the shape as it is now
    std::vector<Old> line;              // the tiles with the hand-drawn line it was made from
};
struct Last { uint64_t state, layer; Brush brush; uint32_t color; double zoom; std::vector<Point> way; Held tool; };
```

At most one of `stroke`, `live` and `lifted` is there at a time.

A new drawing has one empty layer named `Layer 1`. New layers are named `Layer n`, where `n` starts at the count of layers plus one and goes up until no layer has that name. Loaded layers get the ids 0, 1, 2 and so on.

### 8.2 `Tries<T>`: changing one thing many times

Shapes and pieces keep their own way back while they can still be changed.

```cpp
template <class T> struct Tries {
    T now; std::optional<T> held; std::vector<T> back, forth;
    bool change(T to);          // same as now: false. Else back.push(now), now = to, forth.clear()
    void pull(auto&& pulled);   // held = held or now; now = pulled(*held)
    void let_go();              // if held: was = held, to = now; now = was; held = none; change(to)
    bool turn(bool go_back);    // moves one step between back, now and forth; false if there is none
    bool can_redo() const;      // forth is not empty
};
```

So any number of pulls before the hand lets go is one change, and none if it ends where it began.

### 8.3 History

A step holds what is different on its other side. Undoing it swaps the present values with the kept ones and puts the swapped step on the other stack. The same code does undo and redo.

| Change | Holds |
| --- | --- |
| `Tiles` | layer id, list of `Old` |
| `Opacity`, `Mix`, `Name`, `Place` | layer id, the former value (`Place`: index from the lowest) |
| `Added` | layer id |
| `Removed` | the whole layer, and its index |
| `RefAdded`, `RefRemoved`, `RefPose`, `RefOpacity`, `RefAbove` | the same for reference images |

```cpp
struct Step { std::vector<Change> changes; uint64_t state, before, after; };   // before, after: the marked layer
struct History {
    std::deque<Step> back; std::vector<Step> forth;
    uint64_t kept = 0;       // weight of `back`
    uint64_t state = 0;      // the number of the present state; undo comes back to the same number
    uint64_t last = 0;       // the highest state number given out
    uint64_t changes = 0;    // goes up with any change, also with undo; never down
    bool open = false;       // the hand is still busy with the last step
};
```

- **`add(changes, before, after)`**: `open = false`, `changes++`, clear `forth`, push a step with the present `state`, then `state = ++last`. While `kept > 1024` and there is more than one step, drop the oldest one.
- **Weight** of a step: one for each `Old` with pixels, the tiles of all levels of a removed layer, and for a removed reference `(pixel bytes + file bytes + 262143) / 262144`. 1024 tiles are 256 MB. The last step can always be undone, however big it is.
- **`go_on(change, chosen)`** is for sliders and drags. If `open`, and the last step holds exactly one change of the same kind for the same thing (`Opacity`, `Place`, `RefPose` or `RefOpacity`), only `changes++`: the first value is all that undo needs. Else `add` it and set `open`.
- **`close()`** when the hand lets go: if `open` and the value is what it was before the step, remove the step and restore its `state` number.
- **`turn(step)`** goes through the changes from the last to the first, applies each and collects the opposites in that order. So the way back goes the other way round.
- **`undo`** marks the layer `before`, **`redo`** marks `after`. Both do `changes++` and set `state` to the number in the step; the step that goes to the other stack takes the present one.
- **`lift_last()`** puts back the tiles of the last step without taking the step back, and gives what was there. It is used when `S` turns a stroke into a shape.

### 8.4 What the hand does

| Function | Rule |
| --- | --- |
| `press(brush, color, zoom, touch)` | `settle()`, then begins a stroke with `locked` of the marked layer |
| `follow(touch)` | the stroke follows |
| `tick(now)` | once a picture: `show_shape()`, `show_piece()`, then `stroke.rest(now)` and `stroke.show()` |
| `lift()` | ends the stroke; `live.shape.let_go()`; lets the piece go; `history.close()`. A shape or a piece stays open |
| `settle()` | `lift()`, then puts down the piece and ends the shape, each as one step |
| `add_tiles(old)` | one `Tiles` step for the marked layer |

Ending a stroke: `stroke.lift()`, take `way()`, then `finish()`. If it gives no tile there is no step and `last` stays. It only compares pixels for Blend: any other stroke that covered something is a step, even if every pixel looks as before. Else add the step, and set `last` with the new `state`, the layer id, brush, `paint`, zoom, way and `Held`.

### 8.5 Undo and redo

`undo()`:
1. `lift()`.
2. If the shape or the piece has a change to go back to, go back by that one. Done.
3. If a piece is taken up (it is where it was taken from), put it down. Done.
4. End the shape as a step. Then undo the last step of the history, and mark the layer it names.

So undo right after drawing a shape takes the shape away in one go, and for a shape made with `S` it first brings the hand-drawn line back (see 8.6).

`redo()`: nothing while a stroke is being made. Then `lift()`. With a shape, redo only its own changes. With a piece, redo its changes; if it has none and has been moved, nothing; else put it down and go on. Then redo the history.

`can_undo` = there is a shape or a piece, or `back` is not empty. `can_redo` = with a shape: the shape can. With a piece that can: yes. Else: no moved piece, and `forth` is not empty.

### 8.6 Shapes on a layer

- **`begin_shape(shape, brush, color, zoom)`**: `settle()`, then a `Live` with `Held{feel.mouse}`: a shape drawn by hand has the same pressure everywhere, also with a pen. Its stroke begins without painting anything: split the constructor in 7.5, so that its last line (the first dab or line) is a step of its own.
- **`reshape(shape)`** while it is first dragged out: sets `now` without a way back, `stale = true`.
- **`pull(grip, from, to, alter)`**: `shape.pull(was -> was.pulled(grip, from, to, alter))`, `stale = true`.
- **`show_shape()`**: if `stale`, `stroke.redraw(shape.now.outline(), tool)`. Then `stroke.go_on()`, which lays a portion of it, and paints it with the last one: `history.changes++`. So a large shape takes several pictures, and is seen as it was until then. While the hand pulls it, one that was begun is brought to its end first.
- **`perfect()`** (key `S`), after `lift()`:
  - With a live shape: change it to `regular()` (section 9.5). Gives true.
  - Else put down the piece. If `last` is not of the present `state` and marked layer, false. `Shape::meant(last.way, 1 / last.zoom)` (section 10); none gives false. Then `line = history.lift_last()`, and a `Live` with the brush, color, zoom and `Held` of `last`, and with `line`.
- **`end_shape()`**: put down the piece, `show_shape()`, `tiles = stroke.finish()`. For each `Old` in `line`: replace the entry of the same tile in `tiles`, or add it. Add a step if there are any. The first undo then shows the hand-drawn line, the second one takes that away.

### 8.7 Layers

All of these `settle()` first, except the ones marked with *, which only end the stroke, the shape and the piece, so that they can go on as one step until `lift()`.

| Function | Rule |
| --- | --- |
| `choose(id)` | marks it |
| `toggle_layer(id)`, `toggle_lock(id)` | no undo step |
| `add_layer()` | an empty one above the marked one, which is marked then |
| `delete_layer(id)` | not the last one. If the marked index is at or above it and not 0, it goes down by one |
| `move_layer(id, to)` * | `go_on(Place)`; the same layer stays marked |
| `fade_layer(opacity)` * | the marked one; `go_on(Opacity)` |
| `rename_layer(id, name)`, `mix_layer(mix)` | one step each, none if nothing changes |
| `can_merge()` | the marked one is not the lowest, it and the one below are shown, and the lower one is Normal or the upper one is Multiply |
| `merge_down()` | see below |

**Merging** keeps the look: if the lower layer's opacity is not 1, `fade` all its tiles by it and set it to 1. Then `lay` each tile of the upper layer on it with the upper one's opacity and mix. Remove tiles that are blank. One step holds, in this order, `Tiles` of the lower layer, its former `Opacity`, and `Removed` for the upper one. The lower layer keeps its name and mix.

### 8.8 What is seen

- `pixel(x, y)`: all layers that show, from the lowest up, with `over`.
- `pixel_of(n, x, y)`: only the lowest `n` layers. Fill uses it.
- `seen_pixel(x, y)`, for the eyedropper: references that are behind, then `pixel` as one Normal layer, then references in front. So layers multiply with each other but never with an image behind them.
- `flatten(level, key, to)`: a tile of all layers together at a level, after `refresh`. False if there is nothing.
- `bounds()`: all layers that show. `all_bounds()`: references that show as well.

### 8.9 What counts as unsaved

```cpp
struct Mark { uint64_t state; std::vector<uint64_t> hidden, locked, hidden_refs; bool shape; bool operator==(const Mark&) const = default; };
```

`shape` is true with a live shape or a piece that has been moved. The drawing is unsaved if its `Mark` differs from the one at the last save. Undoing back to the saved state makes it saved again.

---

## 9. Poses and shapes

### 9.1 Points and poses

```cpp
// port: pose
static Point plus(Point a, Point b)    { return {a.x + b.x, a.y + b.y}; }
static Point minus(Point a, Point b)   { return {a.x - b.x, a.y - b.y}; }
static Point times(Point a, double k)  { return {a.x * k, a.y * k}; }
static double dot(Point a, Point b)    { return a.x * b.x + a.y * b.y; }
static double cross(Point a, Point b)  { return a.x * b.y - a.y * b.x; }   // above 0: b is to the right of a
static double length(Point a)          { return std::hypot(a.x, a.y); }
static double angle(Point a)           { return std::atan2(a.y, a.x); }
static Point rotate(Point a, double r) { double c = std::cos(r), s = std::sin(r); return {a.x * c - a.y * s, a.x * s + a.y * c}; }

constexpr double STEP = std::numbers::pi / 12;                     // exact angles go in steps of 15 degrees
static double in_steps(double a) { return std::round(a / STEP) * STEP; }

enum class GripKind { Node, Bend, Edge, Turn, Whole };
struct Grip { GripKind kind; int node = 0; double x = 0, y = 0; };  // Edge: x and y are -1, 0 or 1
enum class Sides { Pass, Stop };                                    // may a side be pulled past the other one?

struct Pose {                                                       // a box; w and h go from the middle to the sides
    Point mid; double w, h, turn = 0;
    Point at(double x, double y) const { return plus(mid, rotate({x, y}, turn)); }
    Pose pulled(Grip g, Point from, Point to, bool alter, Sides sides) const {
        Pose out = *this;
        if (g.kind == GripKind::Edge) {
            Point way = rotate(minus(to, from), -turn);
            double nw = w + g.x * way.x / 2, nh = h + g.y * way.y / 2;
            double least_w = std::min(4.0, w), least_h = std::min(4.0, h);
            if (g.x != 0 && g.y != 0 && !alter) {                   // a corner keeps the proportions
                Point diag{g.x * w * 2, g.y * h * 2};
                double k = 1 + dot(way, diag) / dot(diag, diag);
                if (sides == Sides::Stop) k = std::max(k, std::max(least_w / w, least_h / h));
                nw = w * k; nh = h * k;
            } else if (sides == Sides::Stop) { nw = std::max(nw, least_w); nh = std::max(nh, least_h); }
            out.mid = at(g.x * (nw - w), g.y * (nh - h));           // the opposite side stays
            out.w = std::max(std::abs(nw), 0.5); out.h = std::max(std::abs(nh), 0.5);
        } else if (g.kind == GripKind::Turn) {
            double t = turn + angle(minus(to, mid)) - angle(minus(from, mid));
            out.turn = alter ? in_steps(t) : t;
        } else out.mid = minus(plus(mid, to), from);
        return out;
    }
};
```

`alter` is the Shift key. References and pieces use `Sides::Stop`, forms use `Sides::Pass`.

- `wider(by)`: `w + by`, `h + by`.
- `corners()`: `at(-w, -h)`, `at(w, -h)`, `at(w, h)`, `at(-w, h)`.
- `bounds()`: floor of the smallest and ceil of the largest corner values.
- `holds(q)`: turn `q - mid` back; `|x| <= w && |y| <= h`.

### 9.2 Handles of a box

`unit` is how many places a unit of the screen covers. `grips(unit, by)` puts handles on the box made wider by `by`:

- eight at the corners and the middles of the sides, row by row. The ones in the middle of the upper and lower side only if `2w >= 56 unit`, those of the left and right side only if `2h >= 56 unit`;
- **Turn** at `(0, -(h + by) - 26 unit)`.

### 9.3 Kinds of shapes

```cpp
enum class Form { Rectangle, Ellipse, Triangle };
struct Straight { std::vector<Point> corners; bool closed; };   // a line has two corners
struct Curve    { std::vector<Point> places; };                 // cubic pieces: start, then two controls and an end for each
struct Formed   { Form form; Pose pose; };
using Shape = std::variant<Straight, Curve, Formed>;
```

- **`line(a, b, exact)`**: `exact` (Shift) puts `b` at `a + rotate({|b - a|, 0}, in_steps(angle(b - a)))`. This is `exact_end(a, b)`.
- **`formed(form, a, b, even)`**: a box with two corners at `a` and `b`. `even` (Shift) takes the larger of width and height for both, each with its own sign. Half sizes are at least 0.5.
- **`turned(angle)`**: the shape after the canvas turned around its origin. The app makes forms in the turned view and turns them back, so that they are upright on the screen.

The triangle has its tip at `(0, -h)` and its lower corners at `(w, h)` and `(-w, h)`.

### 9.4 Outline and handles of a shape

```cpp
// port: outline
static std::vector<Point> ellipse_outline(const Pose& p) {
    double most = std::max({p.w, p.h, 1.0});
    int n = int(clamp(std::ceil(std::numbers::pi / std::acos(1 - 0.1 / most)), 16.0, 4096.0));
    std::vector<Point> out;
    for (int i = 0; i <= n; i++) {
        double a = double(i % n) / n * 2 * std::numbers::pi;
        out.push_back(p.at(p.w * std::cos(a), p.h * std::sin(a)));
    }
    return out;
}
static Point on_piece(Point a, Point b, Point c, Point d, double t) {
    double u = 1 - t;
    return plus(plus(plus(times(a, u * u * u), times(b, 3 * u * u * t)), times(c, 3 * u * t * t)), times(d, t * t * t));
}
static void add_piece(std::vector<Point>& out, Point a, Point b, Point c, Point d) {
    double bend = std::max(length(plus(minus(a, times(b, 2)), c)), length(plus(minus(b, times(c, 2)), d)));
    int n = int(clamp(std::ceil(std::sqrt(0.75 * bend / 0.1)), 1.0, 4096.0));
    for (int i = 1; i <= n; i++) out.push_back(on_piece(a, b, c, d, double(i) / n));
}
```

A rectangle goes `(-w,-h) (w,-h) (w,h) (-w,h) (-w,-h)`, a triangle `(0,-h) (w,h) (-w,h) (0,-h)`. A closed straight shape repeats its first corner.

`reach` is how far the line goes to each side (`stroke.reach_of(tool)`). Handles, in this order:

| Shape | Handles |
| --- | --- |
| Straight | `Node(i)` on every corner; a line also has `Bend` in its middle; `Whole` |
| Curve | `Node(i)` on the ends of all pieces (once where a loop closes); a single piece also has `Bend` at `t = 0.5`; `Whole` |
| Formed | those of the box with `by = reach + 10 unit`; `Whole` at `(0, h + by + 26 unit)` |

For the first two, `Whole` is at the middle of the lower side of the box around the outline, and `reach + 26 unit` below it. Only forms have a frame to draw: the corners of the box made wider by `by`.

**Pulling** by `way = to - from`:

- `Node(i)` of a straight shape moves that corner. With Shift it goes to `exact_end` from the corner before it (for the first corner, from the second).
- `Node(i)` of a curve moves that place and both control points beside it, so the pieces still meet smoothly. For the first place of a loop, the last place moves as well.
- `Bend` moves both control points by `way * 4/3`, so the middle moves by `way`. A line first becomes a curve with its control points at one and two thirds.
- `Whole` moves everything.
- A form goes through `Pose::pulled`.

A loop is a curve whose first and last places are the same.

### 9.5 Making a shape regular

`regular()` is what `S` does to a shape that is there:

| Shape | Becomes |
| --- | --- |
| Line | the same middle and length, `exact_end` from the middle to its second corner |
| Closed straight shape | a regular polygon: same mean of the corners, their mean distance from it as the radius, the direction of the first corner, and the same way round |
| Open straight shape | stays |
| Curve | a straight line between its ends |
| Loop | the ellipse that fits it best (`pose_around`, section 10.4) |
| Rectangle, ellipse | a square or a circle with the same area: `w = h = sqrt(w h)` |
| Triangle | three equal sides, the same area: `w = sqrt(w h / 0.8660254037844386)`, `h = 0.8660254037844386 w` |

An ellipse gets turn 0. Rectangles and triangles turn to the nearest 15°.

---

## 10. Recognizing a drawn shape

`Shape::meant(path, pixel)` says which shape a hand-drawn line is meant to be. `pixel` is how many places a px covers. The result is a line, a polyline, a polygon, a rectangle, an ellipse, a circle or a smooth curve; none if the path has fewer than 2 places or is shorter than `12 pixel`.

### 10.1 The order of questions

`evenly(path, n)` gives `n` places along a path at the same distance from each other, the first and last exactly the path's own. `long` is the length of the path.

1. `all = evenly(path, 200)`.
2. **Is it closed?** Look at every pair of a place in the first sixth (0 to 32) and one in the last sixth (167 to 199), and at the two ends. Take the pair that is closest together; `gap` is its distance. A hand often goes on a bit beyond where it began. If `gap <= 0.12 long`:
   - `ring` is the part between the two, with its first place added at the end, then `evenly(ring, 201)`.
   - If it is a closed shape (10.3), that is the answer.
   - Else if `gap <= 0.04 long`, the answer is a smooth loop (10.5).
3. **Is it a line?** `far` is the distance of the ends. Yes if no place is farther than `max(0.04 far, 1.5 pixel)` from the straight line through them, and it never goes back by more than `0.1 far` on its way.
4. **Is it a polyline?** Find the corners (10.2). `marks` is place 0, the corners and place 199. Yes if there are 1 to 8 corners and all sides are straight. Sharpen its corners (10.2).
5. Else it is a smooth curve with those corners (10.5).

"Goes back": with `s` the way along the line between the ends, the largest value of (highest `s` so far − `s`).

### 10.2 Corners and sides

- **Turn** at a place: the angle between the way from 10 places before it and the way to 10 places after it, `|atan2(cross, dot)|`. On a closed line the places go round; on an open one the first and last 10 have none.
- **Corner**: a turn of at least 0.85 radians that is the sharpest within 10 places each way. Of equal ones the first counts: the ones before it must be smaller, the ones after it not larger.
- **Straight side**: no place strays from the line through its ends by more than 0.07 of the distance of its ends. Here and in 10.1 the line goes on without end: `|cross| / length`.
- **Sharpen**: the hand rounds corners, so they are put where the sides would meet.
  1. For each side, leave out a sixth of its places at each end: from `i + k` to `j − k`, both included, with `k = (j − i) / 6` cut to a whole number. Take the mean of the rest and the direction in which they are spread the most: `0.5 atan2(2 Σxy, Σxx − Σyy)` around the mean.
  2. The corner is where the two lines meet. If they are almost parallel (`|cross| < 0.2` of the unit directions), the drawn corner stays.
  3. It also stays if the new one is farther from it than half the distance to the nearer of the two means.
  4. The ends of an open line stay.

### 10.3 Closed shapes

Turn the ring so that it begins at the first corner that was found. With 3 to 8 corners and only straight sides, sharpen them and

- if there are four and every turn is within 0.3 radians of a right angle, it is a **rectangle** (below),
- else it is a closed straight shape.

If not, fit an ellipse (10.4). If it strays by more than 0.09 there is no closed shape. If the shorter half axis is at least 0.8 of the longer one it is a circle with their mean as radius, and its turn is 0.

Rectangle of corners `c0..c3`: `wide = c1 − c0 + c2 − c3`, `high = c2 − c1 + c3 − c0`, `turn = angle(wide + rotate(high, −copysign(π/2, cross(wide, high))))`, `mid` the mean of the corners, `w = |wide| / 4`, `h = |high| / 4`. Then `upright`.

**`upright(pose)`**: `quarters = round(turn / (π/2))`, take them off the turn, and swap `w` and `h` if their number is odd. If less than 0.14 radians are left, the turn is 0.

### 10.4 The ellipse that fits best

`mid` and `turn` come from the mean and the spread as in 10.2. In that frame each place has `u = x²` and `v = y²`. Find `a` and `b` so that `a u + b v` is as close to 1 as possible (least squares):

```
all = Σuu Σvv − (Σuv)²
a = (Σu Σvv − Σv Σuv) / all        b = (Σv Σuu − Σu Σuv) / all
```

Half axes are `1/sqrt(a)` and `1/sqrt(b)`, and it strays by the mean of `|sqrt(a u + b v) − 1|`. If `all`, `a` or `b` is not above 0, it is as good as flat: `w = sqrt(2 Σu / n)`, `h = sqrt(2 Σv / n)`, at least 0.5 each, and it strays by 1. The result goes through `upright`. The last place of the ring, which is the first one again, does not count.

`pose_around(places)` does this for `evenly(places, 201)`.

### 10.5 Smooth curves

A curve is fitted between each two corners on its own, to `evenly(side, 100)`. A loop with corners first begins at one of them (10.3). A loop without corners is fitted as one round curve to its 200 places. It may stray by `0.015 long`.

Try 1, 2, 3, 4, 5, 6, 8, 11, 15, 20 and 26 pieces (a round one from 4 on), and take the first that strays no more than allowed, or the last. The fit is a uniform cubic B-spline:

1. There are `k = n + 3` control points, or `k = n` for a round one. Place `i` belongs to the parameter `i / steps * n`, where `steps` is the count of places, minus one if it is open.
2. Do this 8 times:
   - Build the normal equations with the weights `(1−t)³/6`, `(3t³ − 6t² + 4)/6`, `(3(1−t)³ − 6(1−t)² + 4)/6`, `t³/6`. The two ends of an open curve count 10,000 times. Add `1e-9` to the diagonal, and solve by Gauss without swapping rows.
   - For each place take the way `off` from the curve to it. The longest one is how far the curve strays.
   - Move its parameter by `dot(off, speed) / max(|speed|², 1e-9)`, at most 0.3 each way. Round curves wrap around, open ones are clamped, and their ends stay.
3. Turn each piece into a Bézier: its control points are at one and two thirds between the two middle ones of the four that pull it, its ends are the spline at `t = 0` and `t = 1`.
4. Set the first and last place of an open curve to those of the line, and the last place of a round one to its first.

---

## 11. Fill

`fill(x, y, color, sight)` fills the place around a pixel on the marked layer, up to where the drawing looks different. `color` none clears it (eraser). `sight` is the part of the canvas in the window. It answers

| Result | Meaning |
| --- | --- |
| `Done` | filled, one undo step |
| `Same` | nothing would change |
| `Open` | the place goes on without an end |
| `Vast` | it may have an end, but more than 1024 tiles would have to be searched |

The lines may be on any layer. Reference images do not count. The idea: paint runs only where a round spot fits through, so small gaps do not leak. Then corners that are too tight for the spot are filled with smaller ones, unless they lead to another wide place. Last, the paint goes on a little under the lines so that no pale rim shows.

| Name | Value | Meaning |
| --- | --- | --- |
| `SPOT` | 8 | radius of the spot; gaps up to about 16 places are closed |
| `ALIKE` | 32 | colors that differ by this much in any channel are still one place |
| `UNDER`, `THROUGH` | 2, 6 | how far paint goes under a line, and how much more under a thin one |
| `EDGE` | 40 | empty places around all paint that are searched |
| `MOST_TILES`, `FIRST` | 1024, 16 | tiles to search at most; tiles a side at the start |

### 11.1 Sets of pixels

`Bits` is one bit for each pixel of a part of the canvas in whole tiles, 64 to a word, lowest bit leftmost, rows from the top down. In the formulas `|`, `&`, `~` are the usual ones and `A \ B` is `A & ~B`. Two operations have to be fast:

- **`grow(A, r)`**: everything a round spot of radius `r` covers when its middle is on a pixel of `A`. In the row `dy` from the middle the spot reaches `isqrt(r² + r − dy²)` to each side. For each row of `A` that is not empty, go from `dy = r` to 0, widen a copy of the row by one pixel a time with shifts (it only gets wider), and OR it into the rows `y − dy` and `y + dy`.
- **`flood(A, M)`**: everything in `M` that can be reached from `A & M` by going up, down, left and right. Keep a stack of words that got new bits. For a word: spread its bits left and right inside `M` (doubling steps 1, 2, 4 .. 32), then hand them to the words above, below and beside it, and push those that got new ones.

`sides(A, n)` tells for the left, upper, right and lower side whether `A` comes closer than `n` pixels.

`swept(W, r) = grow(~grow(W, r), r)` is all that a spot covers that stays clear of `W`.

### 11.2 What is a wall

`apart(a, b)` is the largest difference of any of the four channels. For the clicked pixel take

- `own` = the pixel of the marked layer,
- `seen` = `on_paper(pixel(x, y))`, all layers together,
- `under` = `on_paper(pixel_of(at, x, y))`, only the layers below the marked one.

Two sets are made for the part of the canvas that is searched:

- **`all`**: pixels where `apart(on_paper(all layers), seen) > 32`.
- **`below`**: pixels where `apart(on_paper(layers below), under) > 32`, except where the marked layer has a line of its own (`apart(its pixel, own) > 32`; where it has no tile, it has no line, whatever `own` is). It stays empty if the marked layer is the lowest one, is Multiply, or if `own` is opaque: then what is below does not matter.

### 11.3 Where to search

1. `settle()`. If `color` is none and `own` is 0: `Same`. If nothing is painted: `Open`.
2. `whole` = the tiles that hold `bounds()` with 40 more on each side. If the clicked tile is not in there: `Open`.
3. Begin with the tiles in sight that are in `whole`, from at most 8 before the clicked one to at most 7 after it (each way), and always with that one.
4. If it is more than 1024 tiles: `Vast`. Make the walls and look for the place (11.4).
5. If the place reaches a side that cannot go on because it is the side of `whole`: `Open`. Else double the search toward each side it reaches (add as many tiles as there are now, up to `whole`), and go to 4.
6. Pour (11.5, 11.6).

### 11.4 Finding the place

`W` is `all`, and `(x, y)` the clicked pixel.

1. **Room.** Find the largest `r` from 8 down to 1 for which a spot of that radius covers the pixel without touching `W`, and its middle that is nearest to the pixel. Of equally near ones the first counts, going by `dy` from `−r` up and then by `dx` from the left. The middle must be inside the search. Past the sides of the search all is free. Else `r = 0` and the pixel itself.
2. **A narrow painted thing**, such as a line: if `own` has alpha above 32 and `r < 8`, the place is simply `flood({pixel}, ~W)`, and it reaches the sides that it comes closer to than 2 pixels. Done.
3. `place = grow(flood({middle}, ~grow(W, r)), r)`, `others = swept(W, 8)`, `least = r`.
4. **A corner of a wide place.** If `r < 8` and going out from the pixel inside `place` (breadth first; left, right, up, down) comes to a pixel of `others`: remember `corner = place`, take the room for that pixel, and set `place = grow(flood({that middle}, ~grow(W, 8)), 8)`, `least = 8`.
5. `others = others \ place`. `reach = flood(place, ~W \ others)`. If `reach` comes closer than 18 pixels to a side, those sides are the answer for step 5 of 11.3.
6. **Corners.** `narrow = least < 8`. While `least > 0`:
   - `k = (least + 1) / 2` if `narrow` (0 if that is `least` again), else `least / 2`. `least = k`.
   - `more = flood(place, place | (swept(W, k) \ others)) \ place`
   - `place |= more \ flood(others, others | more)`, because what leads to another place is a gap.
   - If `narrow`: `others |= swept(W, r) \ place`, `narrow = false`.
7. If there is a `corner`: `place |= flood({pixel}, corner \ others)`, as the clicked pixel is meant in any case.

### 11.5 Under the lines

```
rim    = (grow(place, 1) & below & all) \ place

others = grow(~grow(all, 1), 1) \ place          // the other places; holes in rough lines are none
lines  = ~(place | others)
thin   = lines \ grow(~grow(~lines, 6), 6)       // lines that a spot of radius 6 does not fit in
free   = lines \ below
out    = place
8 times (i = 0..7):
    more    = grow(out, 1) & (i < 2 ? free : free & thin)
    out    |= more \ others
    others |= (grow(others, 1) & lines) \ out    // it comes from the other side as well, so two colors meet in the middle
result = out | rim
```

### 11.6 The new pixels

`paint` is `0xFF000000 | color`, or 0 to clear. On a locked layer (`keeps`) use `thinned(paint, alpha of the pixel)`, where `thinned(p, a) = (channel * a + 127) / 255` for each channel. For a pixel of the result that holds `p`:

1. Not in `all`: `paint`.
2. In `rim`: `with_ground(p, p, paint, 1 − apart(on_paper(pixel), seen) / 255)`.
3. Not `thin`, and `apart(p, own) <= 32` (the line is on another layer): `paint` if `share_of_line(all layers on paper, seen) < 0.9`, else `p`.
4. Else, if `own` is not 0 or it is not `thin`: `p = with_ground(p, own, now, 1 − share_of_line(marked layer, own))`, where `now` is `paint` (locked: thinned by the alpha of `own`).
5. If it is `thin`, `own` has alpha up to 32, the layer is not locked and `paint` is not 0: `p = over(paint, p)`, so the paint goes behind the line.

**`share_of_line(source, ground)`** tells how much of an edge pixel is line. Of the 5×5 pixels around it take the one that differs most from the ground (largest sum of squares of the four differences) as `far`. The share is `dot(this pixel − ground, far) / dot(far, far)`, clamped to 0..1, or 0 if nothing differs.

**`with_ground(p, was, now, part)`** swaps a part of the ground: `alpha = round(clamp(p.a + (now.a − was.a) * part, 0, 255))`, and each color is `round(clamp(p.c + (now.c − was.c) * part, 0, alpha))`.

Make all new tiles before putting any in place, since the edges are told by their neighbors. Leave out tiles that do not change, remove blank ones. No tile left: `Same`.

---

## 12. Pieces: select and move

A piece is a part of the marked layer that can be moved, resized and turned until it is put down. Three rules hold:

1. **The layer does not change before the first pull.** Taking a piece up and putting it down again is no change at all.
2. **Every pose is drawn from the original pixels**, never from the last result. So a piece is blurred once at most, however often it is changed.
3. **Moves go by whole pixels** and are exact copies. Back at its first pose, every pixel is as before.

```cpp
struct Piece { size_t w, h; std::vector<uint32_t> pixels; };    // (w + 2) * (h + 2) pixels: an empty border of 1
struct Lifted {
    Piece piece;
    std::optional<Small> small;           // the piece halved `across` and `down` times
    Area home; Pose first;                // where it was taken from
    Tries<Pose> poses;
    bool stale = false, rough = false;
    std::map<Key, Pixels> before;         // what every tile held that the piece was ever on; empty for no tile
    std::map<Key, Pixels> rest;           // the tiles of `home` without the piece
    std::vector<Key> on;                  // the tiles that it is on now
};
```

### 12.1 Taking it up

`take_up(around)` takes the whole layer (none) or what is inside a lasso, and answers `Done`, `Nothing` or `Vast`.

1. `settle()`. `all` = the bounds of the marked layer; none gives `Nothing`.
2. With a lasso of at least 3 places (else `Nothing`): cut `all` to the box around them, floor and ceil. Empty gives `Nothing`.
3. More than 64,000,000 pixels: `Vast`.
4. Copy the pixels of the layer that are not 0 and are marked by the lasso. Nothing copied: `Nothing`. Shrink the box to what was copied; that is `home`.
5. `first` is the pose with the middle of `home` and half its size.

**Inside the lasso** is what the closed line goes around at least once in total (nonzero winding), tested at pixel middles. For each row at `y + 0.5`, collect where the line crosses it with +1 for down and −1 for up; an edge counts from its upper end up to but not including its lower end. Sort by `x`, add up, and while the sum is not 0 mark the pixels from `ceil(x_i − x0 − 0.5)` up to `ceil(x_{i+1} − x0 − 0.5)`.

### 12.2 Pulling it

Handles are those of the box with `by = 10 unit`; the piece has no `Whole` handle. A drag inside the box made wider by `10 unit` moves it. That extra room makes thin pieces easy to grab.

`pull_piece(grip, from, to, alter)`: for `Whole`, round each part of the way to whole places first. Then `poses.pull(was -> was.pulled(grip, from, to, alter, Sides::Stop))`, or `was` itself if there is no way, and `stale = true`.

Letting go: `poses.let_go()`. If the last picture was a rough one, `stale = true`, so the sharp one is made.

### 12.3 Showing it

`show_piece()` runs once a picture, if `stale` and the pose is not `first` or something was changed before. Then `history.changes++`.

1. **Smaller copies.** `halvings(size, goal)` counts how often `size` can be halved (rounding up) as long as it is above 1 and `goal * 2 <= size`. `across = halvings(W, 2 pose.w)`, `down = halvings(H, 2 pose.h)`, with `W, H` the size of the original piece. Halve the piece that often in width and then in height; each pixel is the mean of two, `(a + b + 1) >> 1` for each channel. If the size is odd, the last pixel is the mean of the last one and the empty border, not a copy.
2. **Rough** while the hand holds it and `4 w h > 1,500,000`: the nearest pixel instead of a mean of four.
3. The first time, make `rest` for each tile of `home`: the tile with every pixel cleared that the piece has.
4. Go through the tiles of `home` (first time), of `on`, and of the pose's bounds with 1 more to each side. Draw the piece on an empty tile `top`. If it is not on the tile, was not before, and the tile is not one of `rest` the first time, skip it. Keep `before` the first time a tile comes up. The new tile is `top` over `rest` (or over `before` if there is no `rest`). Blank means no tile.
5. `on` = the tiles it is on now.

**Drawing it on a tile.** With `c, s` the cosine and sine of the turn, `W, H` the size of the original piece, `p` the copy that is used:

```
kx = W / (2 pose.w) / 2^across       ky = H / (2 pose.h) / 2^down
du = c * kx                          dv = -s * ky                       // for each pixel to the right
left = key.x * 256 + 0.5 - mid.x     dy = key.y * 256 + 0.5 - mid.y + y
u = (left * c + dy * s + pose.w) * kx + 0.5
v = (dy * c - left * s + pose.h) * ky + 0.5                             // at the left end of row y, border included
```

Draw only where `u` stays within `1/1024` and `p.w + 1 − 1/1024`, and `v` the same with `p.h`. That margin is a **must**: steps are rounded to fixed point and could otherwise read outside.

Then step along the row in fixed point with 20 bits after the point. With `x0` the first pixel that is drawn, begin at `round((u + du x0) 2^20)` and `round((v + dv x0) 2^20)`, and add `round(du 2^20)` and `round(dv 2^20)` for each further one:

- If `du` is exactly 1, `dv` 0 and both starts are whole: copy the run.
- If rough: add half a pixel, take the pixel at the whole part.
- Else mix four pixels with 8-bit weights `f = (u >> 12) & 255`: first left with right in both rows, then the upper with the lower one, each time `(a * (256 − f) + b * f + 128) >> 8` for every channel. If all four are the same, take that.

### 12.4 Putting it down

- **`end_piece()`**: let go, show, then one `Tiles` step of all entries of `before` that differ from the layer now. None: no step.
- **`delete_piece()`**: show the layer without it, then the same step.

A piece on a locked layer cannot be moved: the app refuses to take it up (section 19.9). The marked layer must not change while a piece is up; every function that could do that puts it down first.

### 12.5 Speed

At 2000×2000 this needs care: reuse the two tile buffers, swap instead of copying where the tile under the piece is empty, keep `rest`, and use the plain copy for moves.

---

## 13. Reference images

```cpp
struct Reference {
    uint64_t id; std::string name;
    Pose pose;                        // half sizes in places
    float opacity = 1; bool shown = true;
    bool above = true;                // in front of the painted layers, or behind them
    uint32_t w, h;
    std::vector<uint8_t> pixels;      // straight RGBA, w * h * 4 bytes
    std::vector<uint8_t> raw;         // the image file as it was, for saving
    bool shows() const { return shown && opacity > 0; }
};
```

- A name is the file's name with its ending but without its folders, also if the path of a file was pasted. A pasted picture is `Image n`, where `n` is chosen like that of layers.
- New ones come on top.
- `pixel_at(x, y)`: turn the place back into the box, take the nearest pixel, `alpha = round(a * opacity)`, each color `(c * alpha + 127) / 255`. Outside of the box it is 0.
- `reference_at(p)`: those in front first, the topmost first; then the same for those behind. Only ones that show.
- The step functions are `add`, `delete`, `set_above` (one step each), `fade` and `pose` (one step until the hand lets go), and `toggle` (no step).
- They are never in an exported picture, and no brush changes them.

---

## 14. The file format

All of this section is a **must**. Numbers are little endian. `f32` and `f64` are IEEE floats by their bits. A *text* is a `u32` count of bytes and then UTF-8 without a zero at the end.

### 14.1 The whole file

| Part | Type | Notes |
| --- | --- | --- |
| Magic | 8 bytes | `BLOODRAW` |
| Version | u32 | 1 to 4; 0 is read like 1 |
| Camera | 3 × f64 | x, y, zoom of the upright camera (section 6) |
| *Version 1 only:* tiles | tiles | of a single layer named `Layer 1`; the file ends here |
| Count of layers | u32 | at least 1 |
| Marked layer | u32 | from the lowest; larger than the last means the last |
| Layers | layer × count | from the lowest up |
| *Version 3 and 4:* count of references | u32 | version 4 always has it, also when it is 0 |
| References | reference × count | from the lowest up |

**Layer**

| Part | Type | Notes |
| --- | --- | --- |
| Flags | u32 | version 2 and 3: shown if not 0. Version 4: 1 shown, 2 locked, 4 Multiply |
| Opacity | f32 | 0 to 1 |
| Name | text | |
| Tiles | tiles | |

**Tiles**

| Part | Type | Notes |
| --- | --- | --- |
| Count | u32 | |
| For each: column, row | 2 × i32 | |
| Length | u32 | |
| Data | bytes | one zstd frame that unpacks to exactly 262,144 bytes: 65,536 pixels of `0xAABBGGRR`, row by row |

**Reference**

| Part | Type | Notes |
| --- | --- | --- |
| Flags | u32 | 1 shown, 2 in front of the paint |
| Opacity | f32 | 0 to 1 |
| Pose | 5 × f64 | middle x, middle y, half width, half height, turn in radians |
| Name | text | |
| Length, image | u32, bytes | the image file as it was |

### 14.2 Writing

- **Version**: 4 if any layer is locked or multiplies; else 3 if there are references; else 2. So older apps can open whatever they understand.
- Tiles are sorted by row, then by column, so the same drawing always gives the same bytes from the same packer.
- Any level of zstd is fine. Checked: the present app reads tiles packed with libzstd at levels 1, 3 and 19, with and without a checksum or a stored size, and libzstd reads the tiles of the present app. The packed bytes differ between the two, so compare unpacked tiles in tests, not files. Level 1 to 3 suits saving; rescue copies pack while the user paints.
- A live shape or a piece must be put down (`settle`) or shown first; what is in the tiles is what is saved.
- The file is replaced in one step: write a new file in the same folder, flush it, rename it over the old one, flush the folder. The present app gives the new file the mode 0644 less the umask, even if the old one had other rights, and puts it in place of a symbolic link. **Choice**, and better: keep the rights of the old file and follow the link.

### 14.3 Reading

Reading makes a whole new drawing or fails. It never touches the open one. Texts after `Could not open NAME: `:

| Problem | Text |
| --- | --- |
| Shorter than 8 bytes, or another magic | `it is not a Bloodraw drawing` |
| Version above 4 | `it is from a newer Bloodraw` |
| Anything below | `it is damaged` |

Damaged means: the data ends too early; no layers; an opacity that is not in 0..1 (test it as `!(o >= 0 && o <= 1)`, so NaN fails too); a name that is not UTF-8; the same tile twice in a layer; a tile that does not unpack to exactly 262,144 bytes; a pose with a number that is not finite or a half size that is not above 0; an image that cannot be read or is empty.

A camera with numbers that are not finite, or a zoom outside of 0.05..32, is no fault: use `Camera{}`. Bytes after the end are ignored.

Never trust a length: compare it with what is left before taking or reserving anything.

### 14.4 Two small files

An empty drawing, 67 bytes:

```
42 4c 4f 4f 44 52 41 57  02 00 00 00                              BLOODRAW, version 2
00 00 00 00 00 00 00 00  00 00 00 00 00 00 00 00                  x 0, y 0
00 00 00 00 00 00 f0 3f                                           zoom 1
01 00 00 00  00 00 00 00                                          one layer, the first is marked
01 00 00 00  00 00 80 3f  07 00 00 00  4c 61 79 65 72 20 31       shown, opacity 1, "Layer 1"
00 00 00 00                                                       no tiles
```

The same with a locked layer has `04` as its version, `03` as the layer's flags, and `00 00 00 00` at the end for no references.

### 14.5 Images

Readable: PNG, JPEG, WebP (the first picture of an animation), GIF (the first picture), BMP, QOI and PPM (`P3` and `P6`; stb_image reads `P3` since version 2.31). The kind is told by the bytes, not by the name.

| Problem | Text |
| --- | --- |
| More than 32,000,000 pixels | `the image is too large` |
| Unknown kind | `the image format is not supported` |
| Cannot be read | `the image is damaged` |
| No pixels | `the image is empty` |

- Look at the size in the header before unpacking.
- Pixels become straight 8-bit RGBA. Of 16 bits, take the upper 8. Color profiles and gamma are ignored.
- **The orientation in the EXIF data of a photo is ignored.** Do not add it for files that are opened: the saved pose has the shape of the image as it lies, so the picture would be stretched.
- `raw` is the file as it was. BMP and PPM are kept as PNG instead, since they are not compressed.

---

## 15. Export

`picture(drawing, part, bare)` makes the picture, `export` writes it as a PNG in one step (new file, then rename; mode 0644 less the umask).

1. `all` = `bounds()` of the painted layers that show. None: `all that is drawn is hidden` if any layer has a tile, else `nothing is drawn yet`.
2. The area is `part`, exactly, or `all` with a margin of 16 pixels on each side. If `part` does not meet `all`: `nothing is drawn there`.
3. For level 0 to 5: `x0 = (area.x0 >> level) − margin`, `width = ((area.x1 − 1) >> level) + 1 + margin − x0`, and so on. Take the first level where neither side is over 30,000 and the picture has at most 64,000,000 pixels. None, or if the PNG cannot be made: `the drawing is too big for a picture`.
4. Put the tiles of that level together with `flatten`. Pixels go through `on_paper`, or, if `bare` (no white paper), through `straight`. What no tile covers is white, or 0.

The result says how many places became one pixel (`1 << level`), and the app tells the user if that is more than 1. References are never in it.

`with_ending(path, ending)` adds the ending if the file name has no dot after its first letter.

---

## 16. Rescue copies

A drawing with unsaved changes is copied to a private folder while the user works. After a crash, a closed session or a power cut, the next start brings it back.

### 16.1 Files

- **Folder**: `$XDG_STATE_HOME/bloodraw`, or `$HOME/.local/state/bloodraw`. A variable that is empty counts as not set. Made when it is first needed. Without a folder or a start time (below) no copies are made or brought back.
- **Name**: `PID-START.bloodraw`, where `START` is the start time of the process: field 22 of `/proc/PID/stat`. Count from behind the last `") "`, as the program's name may hold anything; it is the 20th word from there. The start time tells a process from a later one with the same number.
- **Content**: a drawing file (section 14), then the path of the file that the drawing belongs to (empty if none). It is the real path, like that of `realpath`: absolute, with links followed; or the path as it is if that fails. Then the length of that path as u32.
- Written with access rights 0600, in one step and flushed to the disk.

### 16.2 When

A copy is due if the drawing has unsaved changes and the last copy is not of the present state. The state is: number of the drawing in this run, its `Mark`, `history.changes`, the marked layer and the upright camera.

The next copy does not start before `start of the last + max(10 s, 1 µs for each byte of it)`.

### 16.3 How

The slow part runs in a thread of its own; the app goes on. There is one job at a time. While the app is busy (22.2), none is begun and nothing is forgotten.

1. **`next_job`** on the main thread: copy up to 16 tiles whose packed form is missing or old (compare `rev`), and move the store of packed tiles and image bytes into the job. If those were all, add the outline (all that a file holds besides pixels) and the state.
2. **`run`** in the thread: pack the tiles into the store. With an outline: put the file together, write it, then drop packed tiles that are not in the outline.
3. **`take`** on the main thread: the store comes back. Without an outline the next job follows at once (the app looks every 4 ms). With one: set the time of the next copy. A fault is told once (`Could not keep a copy of what is not saved: WHY`) and not again until a copy worked.

The store belongs to one drawing. Clear it when another one is opened, since the same layer ids then mean other tiles.

A copy is a state between two pictures. Handing over 16 tiles at a time keeps the pause short, but the painting may go on between two jobs, so the outline is only made by the job that finds nothing else missing.

### 16.4 Deleting

`forget()` is called when the drawing is saved, or nobody wants it, or the app ends in the normal way, and before another copy is brought back. It deletes this app's copy and the one that the drawing was brought back from, and forgets which state was copied, so the same state can be due again. If a session ends (section 22.1), a last copy is made at once and stays.

### 16.5 Bringing back

At the start without a file, look for the latest copy. When a file is opened, look for a copy that belongs to it. A copy may also be opened by hand.

1. List the files whose name ends with `.bloodraw` and does not begin with a dot. Take the name without the ending and split it at dots; the last part must be `NUMBER-NUMBER`, else leave the file alone. Leave it alone as well if that process still runs. Sort by time, the latest first.
2. Read the path at the end. If that file is newer than the copy, the path is dropped: the drawing comes back without a file.
3. If a path was asked for, take its real path as well, and only take a copy with that path, or the copy that is at that path itself.
4. **A name with two parts** (`7-100.8-200.bloodraw`) means that an app was about to bring it back and ended. It may have crashed on this very drawing. Do not try it again by itself: `the last try failed. It is still in FOLDER`. Opened by hand it is tried.
5. Rename the copy to `OLD.NEW.bloodraw`, with the name of this process added. If it is gone, another app was faster; go on with the next.
6. Unpack it. If that fails, rename it back, remember the fault and go on.
7. Show the drawing as unsaved. The copy stays until this app has made one of its own, or `forget()` is called.

If there was a fault and no drawing was found: `Could not bring back the drawing you had not saved: WHY`.


---

## 17. Colors, text, icons and boards

### 17.1 Colors

The interface writes colors `0xRRGGBB`, the engine `0xBBGGRR`. The chosen color is kept as hue, strength and brightness, all 0 to 1, so that a grey remembers its hue.

- **`rgb(hsv)`**: the usual six sectors, each channel `uint(clamp(c, 0, 1) * 255 + 0.5)`.
- **`of(rgb, now)`**: the usual way back, but black only sets the brightness to 0 and keeps hue and strength of `now`; a grey sets the strength to 0 and keeps the hue.

**The wheel** is a ring of hues around a triangle of the present hue. With its middle at `(x, y)`, `corner` the distance of the triangle's corners from it, and `HIGH = 0.8660254037844386`:

| What | Formula |
| --- | --- |
| Hue at a place | `atan2(dy, dx) / 2π`, wrapped to 0..1. Red is at the right, yellow below it |
| Place of a hue | in the middle of the ring |
| Corners | pure hue at `(corner, 0)`, white at `(−corner/2, −corner HIGH)`, black at `(−corner/2, corner HIGH)` |
| Place of a color | `pure = s v`, `white = v − pure`, `black = 1 − v`: `x + corner (pure − (white + black)/2)`, `y + corner HIGH (black − white)` |
| Color at a place | `pure = (dx/corner + 0.5)/1.5`, `tilt = dy/(corner HIGH)`, `white = (1 − pure − tilt)/2`, `black = (1 − pure + tilt)/2`; then `v = pure + white`, `s = pure / v` (0 if `v` is 0) |
| Depth in the triangle | `min(pure, white, black) * corner * 1.5`, below 0 outside |

Outside of the triangle, take the nearest place on its edge first. To draw the wheel, each pixel covers `clamp(distance to the edge in px + 0.5, 0, 1)` of the ring or the triangle, the ring first. In the triangle, each channel is `min(hue's channel * clamp(pure, 0, 1) + 255 max(white, 0), 255)`, without going to the nearest edge.

### 17.2 Boards

A board is a premultiplied picture of one panel. All places and sizes are in units; `scale` px make a unit. It has some more px around it for the shadow, and is at most 16,384 px a side.

- The size is `ceil(w * scale) + 2 * edge` px with `edge = round(around * scale)`.
- Sides of boxes go to whole px: `round(at * scale) / scale`. Text stands on a whole px. So everything is sharp at any scale.
- A frame lies inside of its box: move it in by half its width and take the same off the radius.
- `rule(x, y, w)` is a line 1 px high below `y`.
- `shade` goes from one color to another from top to bottom.
- Shadow of a box, with `dx = max(|x − middle| − w/2 + r, 0)`, `dy` the same: `t = clamp(1 − (sqrt(dx² + dy²) − r) / reach, 0, 1)`, black with alpha `t² * strength`.

### 17.3 Text

One TrueType font, without hinting or kerning, drawn from its outlines (nonzero fill). `size` is the size of the em in units. A letter that the font does not have is drawn as its glyph 0. `fit(text, size, width)` cuts a text that is too long, takes blanks off its new end, and puts `…` there.

Fonts are tried in this order:

1. `/usr/share/fonts/noto/NotoSans-Regular.ttf`
2. `/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf`
3. `/usr/share/fonts/google-noto/NotoSans-Regular.ttf`
4. `/usr/share/fonts/liberation/LiberationSans-Regular.ttf`
5. `/usr/share/fonts/TTF/DejaVuSans.ttf`
6. what `fc-match --format=%{file} sans-serif:fontformat=TrueType` answers

Without any: end with a message that asks to install Noto Sans.

### 17.4 Icons

Icons are SVG paths on a grid of 24×24, drawn as lines with round ends and joins, or filled. The width of the line is given in units of that grid.

Filled ones go on top of a line icon, in the same place and color: Hairs on Brush, Sheet on Layers, Bulb on Dropper, Pupil on Eye, and Drop on Bucket (only on the Brush panel, not in the bar).

| Icon | Drawn | Path |
| --- | --- | --- |
| Brush | line | `M20.4 3.6 L11.2 12.8` |
| Hairs | filled | `M11.4 13.2 C9.4 11.6 6.6 12.6 5.9 15.2 C5.4 17.2 4.6 18.6 2.8 19.6 C6 21.4 11.2 20.6 12.2 17 C12.6 15.6 12.3 14 11.4 13.2 Z` |
| Eraser | line | `M8.6 19.6 L3.9 14.9 A1.6 1.6 0 0 1 3.9 12.6 L12.9 3.6 A1.6 1.6 0 0 1 15.2 3.6 L20.4 8.8 A1.6 1.6 0 0 1 20.4 11.1 L11.9 19.6 Z M8.3 8.2 L15.8 15.7 M8.6 19.6 H20.4` |
| Dropper | line | `M13.6 7.2 L5.2 15.6 L4.2 19.8 L8.4 18.8 L16.8 10.4 M11.6 5.4 L18.6 12.4 M15.2 8.8 L17.6 6.4` |
| Bulb | filled | `M14.4 7.4 L17 4.4 C18.2 3 20 3 20.8 3.8 C21.6 4.6 21.4 6.2 20.2 7.2 L16.8 9.8 Z` |
| Zoom | line | `M10.4 3.8 A6.6 6.6 0 1 0 10.4 17 A6.6 6.6 0 1 0 10.4 3.8 Z M15.3 15.3 L20.4 20.4` |
| Mirror | line | `M12 3.6 V20.4 M9 6.8 V17.2 H3.4 Z M15 6.8 V17.2 H20.6 Z` |
| Undo | line | `M8.6 4.4 L3.8 9.2 L8.6 14 M4.4 9.2 H14.4 A5.3 5.3 0 0 1 14.4 19.8 H9.4` |
| Redo | line | `M15.4 4.4 L20.2 9.2 L15.4 14 M19.6 9.2 H9.6 A5.3 5.3 0 0 0 9.6 19.8 H14.6` |
| New | line | `M5.8 3.4 H13.6 L18.6 8.4 V20.6 H5.8 Z M13.4 3.6 V8.6 H18.4` |
| Open | line | `M3.2 19 V5.4 H9.4 L11.4 8 H20.8 V19 Z` |
| Save | line | `M12 3.6 V14.6 M7.4 10.2 L12 14.8 L16.6 10.2 M4 15.2 V20 H20 V15.2` |
| Export | line | `M3.4 4.8 H20.6 V19.2 H3.4 Z M3.6 16.8 L8.8 11.4 L12.8 15.4 L15.6 12.8 L20.4 17.2 M15.6 8.6 A0.5 0.5 0 1 0 15.6 8.7 Z` |
| Cross | line | `M6 6 L18 18 M18 6 L6 18` |
| Plus | line | `M12 4.6 V19.4 M4.6 12 H19.4` |
| Tick | line | `M5 12.6 L10 17.6 L19 7` |
| Lock | line | `M5.6 11 H18.4 V20.2 H5.6 Z M8.2 10.8 V7.8 A3.8 3.8 0 0 1 15.8 7.8 V10.8` |
| Layers | line | `M3.6 12.4 L12 16.8 L20.4 12.4 M3.6 16.4 L12 20.8 L20.4 16.4` |
| Sheet | filled | `M12 2.8 L21.2 7.8 L12 12.8 L2.8 7.8 Z` |
| Eye | line | `M2.6 12 C6.4 5.6 17.6 5.6 21.4 12 C17.6 18.4 6.4 18.4 2.6 12 Z` |
| Pupil | filled | `M12 8.8 A3.2 3.2 0 1 0 12 15.2 A3.2 3.2 0 1 0 12 8.8 Z` |
| Closed eye | line | `M2.6 11 C6.4 16.4 17.6 16.4 21.4 11 M6 14.2 L4.4 16.8 M12 15.2 V18.2 M18 14.2 L19.6 16.8` |
| Freehand | line | `M3.4 16.2 C5.4 6.4 9.2 5.6 11 11.4 C12.8 17.6 16.6 18 20.6 7.4` |
| Line | line | `M4.6 19.4 L19.4 4.6` |
| Rectangle | line | `M3.8 6 H20.2 V18 H3.8 Z` |
| Ellipse | line | `M12 5.2 A8.6 6.8 0 1 0 12 18.8 A8.6 6.8 0 1 0 12 5.2 Z` |
| Triangle | line | `M12 4.8 L20.6 19 H3.4 Z` |
| Pin | line | `M14.6 3.6 L20.4 9.4 L18.6 11.2 L16.8 10.4 L13.4 13.8 L14.4 16.4 L12.6 18.2 L8.8 14.4 L4 19.2 M8.8 14.4 L5.8 11.4 L7.6 9.6 L10.2 10.6 L13.6 7.2 L12.8 5.4 Z` |
| Bucket | line | `M9.2 3.4 L18.4 12.6 L10.9 20.1 A1.6 1.6 0 0 1 8.6 20.1 L3.4 14.9 A1.6 1.6 0 0 1 3.4 12.6 L10.9 5.1 M3.6 13.4 H17.6` |
| Drop | filled | `M20.6 14.2 C22 16.4 22.6 17.4 22.6 18.5 A2 2 0 0 1 18.6 18.5 C18.6 17.4 19.2 16.4 20.6 14.2 Z` |
| Lasso | line | `M12 4 C17.4 4 20.8 6.6 20.8 9.8 C20.8 13 17.4 15.6 12 15.6 C6.6 15.6 3.2 13 3.2 9.8 C3.2 6.6 6.6 4 12 4 Z M8 15 C5.8 15.4 5.2 18 7.2 18.4 C9.2 18.8 9.8 16.6 8.2 15.4 M7.2 18.4 C7.2 19.6 6.6 20.4 5.4 21` |

---

## 18. Panels

Everything here is in units. `scale` is the display scale of the window, clamped to 0.5..8. A panel is drawn once into a board and kept as a texture. It is drawn again only when its *face* changes: a plain struct with everything that the picture depends on (scale, hovered spot, values, names). Compare faces with `==`.

### 18.1 The parts

Drawing and pointing go by the same list of parts, each a *spot* and its box. The first part that holds a place wins, so small parts come before the row they are on. A place on a panel without a part is `Blank`: it does nothing, but does not reach the canvas either.

**Bar** — 48 high, over the whole width of the window. A part is left out if it does not fit.

| Part | x | Width |
| --- | --- | --- |
| Brush | 4 | 56 |
| Color, Layers, Refs | 60, 106, 152 | 46 each |
| Size, Opacity, Smoothing (sliders) | 206, 322, 438 | 112 each |
| New, Open, Save, Export | the last 188, less 4 at the right | 46 each |
| Zoom, Undo, Redo | left of those with a gap of 10, or ending 4 from the right without them | 46 each |

The files are there if the window is at least `554 + 138 + 10 + 188` wide, the view buttons if they do not begin before 554. The name of the drawing is in the middle of what is left after 554, if that is wider than 120.

**All other panels but the question** are 200 wide, with a title 28 high: `Close` is the box (172, 0, 28, 28), the rest of the title moves the panel.

**Brush** — 206 high.

| Part | Box |
| --- | --- |
| Erase with this brush, Blend with this brush | (4, 0, 22, 28), (26, 0, 22, 28) |
| Studio, Library | (124, 0, 24, 28), (148, 0, 24, 28) |
| Tool 1 to 6 | (0, 28 + 25 i, 200, 25) |
| Freehand, Line, Rectangle, Ellipse, Triangle, Fill, Select | (200/7 i, 178, 200/7, 28) |

**Color** — 302 high.

| Part | Box |
| --- | --- |
| Wheel | middle (100, 122), ring from 73 to 86, corners at 69 |
| The pair of the two colors | (3, 31, 30, 30), which the ring of the wheel leaves free |
| Eraser, Dropper | (4, 184, 26, 26), (170, 184, 26, 26) |
| 16 swatches | (7 + 23.5 (i mod 8), 217 + 23.5 (i / 8), 21.5, 21.5) |
| 8 recent colors | the same from y 273 |

The ring counts from 72 to 89 from the middle, the triangle (inside of 73) as long as its depth is at least −4. The parts above come first. While the hand holds the ring or the triangle, it follows from anywhere.

Swatches: `000000 3b3b3b 7a7a7a b8b8b8 ffffff 6b3f22 b97a4a f0c49a` and `b01218 e84a2a f59a1c fad83a 4fa83d 1f8f8a 2b62c9 6a3aa8`.

**Layers** — `58 + 30 rows + 32` high, topmost layer first.

| Part | Box |
| --- | --- |
| New layer | (0, 0, 28, 28) |
| Opacity slider | (4, 28, 148, 30) |
| Eye of a row | (0, y, 32, 30) |
| Delete of a row | (170, y, 30, 30); not if there is only one layer |
| Row | (0, y, 200, 30) |
| Lock, Multiply, Merge down, with `y` below the rows | (6, y + 5, 28, 21), (38, y + 5, 66, 21), (108, y + 5, 86, 21) |

**References** — the same head and rows; `+` adds an image from a file, and each row can be deleted. Without images there is a space of 44 instead of the rows. At the foot: Paste (6, y + 5, 91, 21) and Behind (103, y + 5, 91, 21).

**Question** — 384×148, in the middle of the window. Three answers (16 + 120 i, 100, 112, 32). The export question also has a tick (12, 48, 196, 30).

**Sliders** go from 10 inside of the left side of their box to 10 inside of the right one.

### 18.2 The look

| Name | Color | Used for |
| --- | --- | --- |
| Panel | `3d3d3d` | body |
| Panel line | `333333` | between rows |
| Bar top, bar low | `595959`, `474747` | shade of the bar and of titles |
| Edge | `282828` | frames |
| Text | `ececec` | text and icons |
| Soft | `a8a8a8` | names, small crosses |
| Chosen | `363691` | marked rows and switches that are on |

- **Panel**: 12 units around it for the shadow (moved down by 1, reach 11, strength 0.42), corners of radius 3, a frame 1 px wide. The title is shaded, with an edge line below, its text of size 12 in the middle at y 18.5, and a cross of 14 at (w − 21, 7), line 2.4. A `+` of the same size and line is at (7, 7) on Layers and References. Both are soft, and white under the pointer.
- **Bar**: shaded, an edge line 1 px high at the bottom. Under the pointer a button gets white with 14% from (x + 1, 3) to 4 above the bottom, radius 4; one that is on 7%. Icons are 22 big at y 6. Their lines are 2.4 for Brush, 1.7 for Eraser, Pin, New, Open and Export, and 1.8 for the rest. Labels are of size 10.5 at y 40.5. What cannot be used is drawn with 35%.
- **Buttons that are on**: Brush, Color, Layers and Refs while their panel is open; Zoom while the view is turned or mirrored; Export while an area is chosen.
- **Color button**: a box of 22×18 at y 8 with a white frame of 40%.
- **Slider**: at y 17 of the bar. A track 2 high of `202020` with 80%, the part up to the knob in the text color, a knob of radius 5.5, and under the pointer a disc of radius 9 in white with 15%. The one of References is at 100% and drawn with 35%, like its percent, while no reference is selected, and has no disc.
- **Rows of tools**: name of size 12.5 at (14, 17), a panel line above each, but not above the first, the marked one and the one after it. An edge line at y 178 is above the draw modes.
- **Rows of layers and references**: marked ones in the chosen color, those under the pointer white with 8%, a panel line above each. Eye 17 big at (9, 6.5), name of size 12.5 at (36, 19.5) and at most 128 wide, cross 13 big at (178, 8.5). Lines are 1.9 for the eye and 2.4 for the cross. The cross is soft; eye and cross turn white when the pointer is on them. The eye and the name of what is hidden have 45%. A locked layer has a lock 13 big at (155, 8.5), line 2.1, and 16 less for its name.
- **Lists that scroll** show which part is in sight by a bar 3 wide at x 196, white with 35%.
- **Buttons at the foot**: radius 3, white with 12%, 22% under the pointer, 4% if they cannot be used, chosen color if on; text of size 11.5, 15 below their top. The Lock button has the lock instead, 15 big, 3 below its top, line 2.1.
- **Percent** beside the opacity slider: size 11.5, middle at x 172, y 47.
- **Draw modes**: icons 18 big with lines of 1.9; the one that is on has a chosen box 4 from the sides and 3 from the top, others under the pointer white with 12%.
- **Eraser and Dropper** on the Color panel: icons 18 big, 4 from the corner of their part, lines of 1.9. The part is a box of radius 3: chosen color while the eraser is the tool or a color is being picked, else white with 12% under the pointer.
- **The two colors** on the Color panel: two squares of 20 with a rim 1.5 wide of the panel's color and a white frame of 45%, 90% under the pointer. The first color is in front, at (5, 33), and the second one behind it, at (12, 40). Under the pointer the title says `Swap the two colors (X)`.
- **Erase and blend** in the title of the Brush panel: icons 15 big with lines of 2.1, soft. The one that is on has a box in the chosen color and is white, and the title says `Erasing` or `Blending` instead of `Brush`. A brush that does that by itself has the icon at 35%.
- **Words for the icons in the title** of the Brush panel, also for the studio and the library: on a strip (4, 31, 192, 21) of `202020`, over the first row, size 11.5. They are `Erase with this brush (Shift+E)`, `Stop erasing (Shift+E)`, `This brush erases already`, the same for blending with `(U)`, `Change the brush (Ctrl+B)`, `Open the library (Shift+B)` and `Close the library (Shift+B)`.
- **Swatches**: radius 2 with a white frame of 22%, 85% under the pointer. The present color has a white frame 2 wide and inside it a black one 1 wide with 60%. Empty places for recent colors are a frame of 10%. A line at y 268 divides the two groups.
- **Markers on the wheel**: a circle of radius 5.5, black 3.2 wide with 55%, and in it white 1.6 wide.
- **Question**: title of size 15 at (16, 36), cut to 352. For leaving, below it at (16, 62) in soft, size 12.5: `If you don't, what you have drawn since is lost.` For exporting, a box of 16×16 at (16, 55), radius 3, in the chosen color if it is ticked, else white with 12%, or 22% under the pointer; in it the Tick, 14 big at (17, 56), line 2.8; the text at (41, 67.5), size 12.5, with 85%, or 100% under the pointer. The first answer has the chosen color, the others `555555`; radius 4, text of size 12.5, 20.5 below the top, and white with 12% over it under the pointer.
- **Note**: 34 high, radius 6, text of size 13 at (16, 21.5), 16 of space at each side.

### 18.3 Texts

| Where | Text |
| --- | --- |
| Bar | tool name (with Fill: `Fill`, or `Clear` with the eraser; with Select: `Select`), `Color`, `Layers`, `Refs`, `40 px`, `45%`, `Smoothing 25%`, `100%` or the turn such as `15°`, `Undo`, `Redo`, `New`, `Open`, `Save`, `Export` |
| Name in the bar | the name, with ` *` if unsaved, size 12 in soft, cut to the free width less 24, in the middle of that, at y 28 |
| Titles | `Brush`, `Color`, `Layers`, `References` |
| Layers | `Multiply`, `Merge down` |
| References | `Paste`, `Behind`; without images `Ctrl+V to paste an image` |
| Question on leaving | `Save the changes to NAME?`; `Save`, `Don't save`, `Cancel` |
| Question on export | `What should be in the picture?`; `Leave out the white paper`; `Everything`, `Choose an area`, `Cancel` |

The Brush button shows the icon of the draw mode, or for freehand a brush, an eraser or a finger that smears, by what the brush does now. The Zoom button shows a mirror while the view is mirrored.

### 18.4 Brush samples

Each row of the brush list shows a stroke that the real engine made, so the list never lies. They are made again only when the scale changes.

- Each is 92×25 units at `k = clamp(scale, 0.5, 2.6)`, drawn on a tile of its own, and stamped at x 102 of its row.
- Color `e4e4e4`. Sizes 6, 5, 9, 15, 5 and 14 times `k`, opacities 1, 1, 0.6, 1, 1 and 0.8, no smoothing.
- A wave of 37 touches, 8 ms apart: for `t` from 0 to 1, `x = (11 + 70 t) k`, `y = (12.5 − 1.6 high sin(6.2832 (t − 0.5))) k`, pressure `0.25 + 0.75 sin(3.1416 t)`, with `high = 2.5` (1.8 for the eraser).
- The eraser first gets a flat band (`high = 0`) of the marker to rub out: size `15 k`, opacity 0.55. The blend brush gets two waves of the marker, size `9 k`, opacity 1: `e4e4e4` for `t` from 0 to 0.45 and `3f9fe0` from 0.55 to 1.

### 18.5 Typing a name

A single line with a caret. If it does not fit, the part before the caret is shown. While all of it is marked it lies on `5a5ad8`, and the next letter replaces it. The box is `202020` with a white frame of 55%, from x 32 to 168 of the row.

---

## 19. What the app does

`App` holds the state and has no idea of SDL or files. Events come in as function calls. What it cannot do itself, it leaves as a *wish*.

### 19.1 State

```cpp
enum class Button { Left, Middle, Right, Pick };                  // Pick is a switch of a pen: takes up a color
struct Hand { double x, y; std::optional<float> pressure; float tilt = 0; bool eraser = false; uint64_t at_ns; };  // px
struct Mods { bool ctrl = false, shift = false, alt = false; };
enum class Wish { Nothing, Open, Save, SaveAs, Export, Paste, AddRef, StopPicking, FullScreen, Quit };
enum class Next { New, Open, Quit };                              // what is about to do away with the drawing
enum class Cursor { Arrow, Cross, Move };
enum class DrawsKind { Free, Line, Rectangle, Ellipse, Triangle, Fill, Select };
```

| Field | At the start | Notes |
| --- | --- | --- |
| `drawing`, `drawing_no`, `camera` | new, 0, `Camera{}` | `drawing_no` goes up whenever another drawing is shown |
| `brushes[6]`, `tool` | section 7.1, Ink | each tool keeps its own settings |
| `former`, `painter` | Ink, Ink | the tool before the eraser; the last tool that takes a color |
| `draws` | Free | the draw mode |
| `color`, `recent` | hue 0.63, strength 0, brightness 0; empty | up to 8 recent colors |
| `places[4]`, `tidy` | see 19.2 | Brush, Color, Layers, References |
| `pointer`, `hover`, `hold` | none | place in px, the spot under it, what the hand holds |
| `selected_ref`, `naming`, `line` | none | |
| `picking`, `cutting` | false | the next click takes a color; the hand chooses an area |
| `path`, `saved` | empty, the mark of the new drawing | |
| `away` | false | a file is being picked in another window |
| `question`, `after_saving` | none | |
| `part`, `bare` | none, false | for the next export; `bare` is kept until the app ends |
| `note`, `note_until` | empty | |

The hand holds one of: nothing, a stroke, the canvas, a turn, a thing on a panel, a panel, a layer's row, the dropper, a new shape, a handle, a new area, a lasso, a reference or its handle.

### 19.2 Where the panels are

- While `tidy`: Brush, Color and Layers (counted with 4 rows) stand under each other at the right, 8 from the side, from the bar on, 8 between them. What does not fit goes to a new column at the left of it. References stands at (8, 56).
- At the start all are open but References.
- Once the user has moved one, `tidy` is over. When the window gets another size, panels in its right half keep their distance to the right side.
- A panel always stays reachable: `x` in 0..`w − 200`, `y` in 48..`h − 28`.
- Layers shows as many rows as there is room for below it, 3 to 12; References 3 to 8. `room = (h − y − 58 − 32 − 8) / 30`.
- On top of each other, from the top: Question, Bar, References, Layers, Color, Brush.
- While the app waits (`away` or a question), everything but the question is a blank spot.

### 19.3 A press

In this order; the first that fits is taken.

1. End naming, and keep the name. Find the hovered spot.
2. The hand holds something already: nothing. One thing at a time.
3. `away` without a question: say `Choose a file in the other window, or press Esc to come back`.
4. On a panel: only the left button counts (19.5).
5. Middle button, or left with Space: hold the canvas; with Shift, turn it.
6. Right button: nothing.
7. `cutting`: begin an area.
8. The pick switch, Alt, or `picking`: hold the dropper and take the color.
9. Ctrl on a reference: settle, select it, and hold it to move it.
10. A reference is selected: its handle under the pointer, or the image itself, is held. Elsewhere it is no longer selected, and the press goes on.
11. A handle of the shape or the piece: hold it.
12. Draw mode Select, on the piece: hold it as a whole.
13. `settle()`.
14. Draw mode Select: begin a lasso if the layer allows it (19.9).
15. The layer does not show, or its lock is in the way, or there is nothing to blend: say so (19.12) and do nothing.
16. Draw mode Fill: fill (19.8).
17. Any other draw mode but Free: hold a shape that has not begun.
18. Begin a stroke.

The eraser end of a pen always rubs out: for 12, 14, 16 and 17 the draw mode counts as Free, and the eraser's own settings are used.

### 19.4 Going on, and letting go

| Hold | While it moves | When it is let go |
| --- | --- | --- |
| Stroke | `drawing.follow` | |
| Canvas | pans | |
| Turn | turns around the middle of the window; stops at quarters if within 0.05 radians | |
| Thing | sliders, ring and triangle follow | other things act now, if the pointer is still on the same spot |
| Panel | moves | |
| Row | after 5 units the layer goes along; at the ends of the list a hidden row comes every 120 ms | |
| Dropper | takes the color | `picking` ends |
| Shape | begins after 4 units, then `reshape` | the handles appear |
| Handle | `pull` | one change |
| Reference | `pose_reference(start.pulled(…, Stop))` | one undo step |
| Lasso | a place every 1.5 px | takes up what is inside, if it went at least 4 units away from its start |
| Area | | see 19.10 |

`drawing.lift()` runs at every release that counts. Letting go of the right button does nothing, of the middle one only if the canvas is held or turned, of the pick switch only if the dropper is held. The left button always lets go. If the hand is lost (the pen went away, or took over from a finger), everything is let go and no button counts. That the window loses the focus only lets go of Space, Ctrl, Alt and Shift.

Pressing or letting go of Shift changes a shape at once, also while the hand rests.

New shapes are made in the turned view: turn both places by `−lean`, make the shape, turn it by `lean`.

### 19.5 On the panels

| Answers when pressed | Answers when let go on the same spot |
| --- | --- |
| sliders, wheel, tools, draw modes, swatches, recent colors, rows, titles | all other buttons |

- **Tool**: `use_tool(i)`. The eraser sets the draw mode to Free. Any tool leaves Fill and Select for Free, but keeps a shape mode.
- **Eraser** button and `E`: to the eraser, or back to `former`.
- **Erase or blend with this brush** (the icons, Shift+`E`, `U`): the brush goes to the drawing as it is, but it erases or blends. It is a state of the app: nothing of it is saved. One of the two can be on. It ends with the same icon or key, when another brush is taken, or when the studio is opened. A brush that does it by itself is left alone, and a note says so. Turning it on ends Select, and blending ends Fill too. Fill clears while erasing is on.
- **The two colors**: the first one is what the wheel, the swatches and the dropper change, and what is painted with. The second one is what brushes can vary toward. It begins as white. A click on the pair or `X` swaps them. Neither is kept between sessions.
- **Choosing a color** goes back to `painter` if the tool takes no color, and keeps the draw mode.
- **Sizes** go from 1 to 500 on a logarithmic slider: `round(exp(t ln 500))`. Opacity is a whole percent, at least 1%. The other sliders are whole percents.
- **Row of a layer**: marks it. A second press within 400 ms names it.
- **Row of a reference**: selects it, or no longer.
- **Dropper**: the color as it is seen, on white paper and with references (`on_paper(seen_pixel)`).
- **Zoom button**: upright if the view is turned or mirrored; else 100% if it is not; else show all.
- **Recent colors**: a color is put in front when it is painted with, unless it is in the list.
- After adding, merging or deleting a layer, its row scrolls into sight.
- If the user closes References by hand, pasting an image does not open it again.

### 19.6 Wheel

Over the canvas: zoom by `1.2^dy` around the pointer; sideways it pans by 60 units a step (`camera.pan(−60 scale dx, 0)`). Zooming stops at 100%: `if (now < 1 && next > 0.98) || (now > 1 && next < 1.02)`, it is 1.

Over a slider: size by `1.15^dy`, rounded, at least by 1; all others by 5%. Do nothing there if `dy` is 0. (The present app then makes the brush smaller by 1, which is a slip.) Over the lists of layers and references it scrolls by a row a step.

### 19.7 Keys

A key is its character without Shift, or a code of SDL. Keys marked with ↻ also work while they repeat.

| Key | Does |
| --- | --- |
| `1` to `6` | Ink, Pencil, Marker, Airbrush, Eraser, Blend |
| `E` | eraser, and back |
| Shift+`E`, `U` | erase or blend with the brush in the hand, and no longer; see 19.5 |
| `X` | swaps the two colors |
| `[` `]` ↻ | size by a step of 1.15; with Shift smoothing by 5% |
| `N` `R` `O` `T` `G` `M` | line, rectangle, ellipse, triangle, fill, select; again: freehand |
| `S` | makes the last stroke or the shape perfect. The hand lets go of a stroke, shape, handle or reference first, and no reference is selected |
| `I` | eyedropper on and off |
| `B` `C` `L` `V` | opens or closes Brush, Color, Layers, References |
| `K` | locks the marked layer, or unlocks it |
| `+` `=` `-`, also on the number pad ↻ | zoom by 1.25 and 0.8 around the middle; also with Ctrl |
| `,` `.` ↻ | turns the view by 15°; not while the hand holds something |
| `H` | mirrors it; not while the hand holds something |
| `F`, Home | shows all of the drawing, upright, below the bar |
| Space | held: the left button moves the canvas |
| Tab | if any panel is open, closes all four. Else opens Brush, Color and Layers, and References if there are any and the user has not closed that panel by hand |
| F11 | full screen |
| Enter | done with the shape, the piece or the reference |
| Delete, Backspace | deletes the selected reference, else the piece if the hand holds nothing |
| Escape | see below |
| Ctrl+Z, Ctrl+Shift+Z, Ctrl+Y ↻ | undo, redo |
| Ctrl+S, Ctrl+Shift+S, Ctrl+O, Ctrl+N, Ctrl+Q | save, save as, open, new, quit |
| Ctrl+E | export |
| Ctrl+V, Ctrl+Shift+V | paste an image, add one from a file |
| Ctrl+A | takes up the whole layer, and goes to Select |
| Ctrl+0 | 100% |
| Ctrl and Alt held | take hold of a reference; eyedropper |

Alt is only looked at while it is held; there are no keys with it.

**Escape**: while cutting, stop that and clear the note. Else, if there is no dropper, no handles and no selected reference, the draw mode becomes Free. In any case the dropper ends, no reference is selected, and `settle()`.

**A question**: only Enter (first answer) and Escape (last answer). **`away`**: only Escape, which wishes `StopPicking`.

**Naming**: letters come in as text. Left, Right, Home, End, Backspace, Delete, Ctrl+A work as usual. Enter and Tab keep the name, Escape does not. A command with Ctrl keeps it and is then carried out. At most 80 letters, no control characters. A name is trimmed; an empty one is not taken.

### 19.8 Fill

`drawing.fill` at the whole place under the pointer, with the color, or with none if the tool is the eraser. `sight` is the box around the four corners of the window on the canvas. After `Done` the color becomes a recent one.

### 19.9 Select

A layer can be selected from if it shows, is not locked and has something on it. Ctrl+A also sets the draw mode to Select, so the next press moves the piece and does not paint over it.

### 19.10 Files, leaving and exporting

- **Unsaved** if `saved` is none or differs from `drawing.mark()`.
- **Name**: the file's name, or `Untitled`.
- **`leave_for(next)`**: end naming, `settle()`. If unsaved, ask; else go on. New shows an empty drawing, Open and Quit are wishes.
- **Answers**: Save wishes to save and goes on once that worked; Don't save goes on; Cancel does nothing. If saving failed or was cancelled, nothing goes on.
- **Export**: end naming, `settle()`, no selected reference, then ask. Everything wishes an export. An area: drag a box, rounded to whole places; smaller than 4 units (or 1 place) does not count; it has to meet the `bounds()` of the painted layers that show. If nothing is painted at all, the export itself says so. The box is drawn with a dimmed rest of the window (section 20).
- **Another drawing** (`show`): sets the drawing, camera, path and mark, `drawing_no++`, lets go of everything. A drawing that was brought back has no mark, so it is unsaved.
- **The camera in files** is `camera.upright(window size)`.

### 19.11 A new reference

It goes to the middle of what is seen below the bar, at most 65% as wide and as high as that, never larger than its own size, half sizes at least 4, upright on the screen (`turn = lean`). It is selected, and the References panel opens unless it was closed by hand.

### 19.12 Notes

A note stays for 2 s and 50 ms for each of its bytes, from the first picture that shows it. The exact texts, where NAME is the layer or file:

| When | Text |
| --- | --- |
| Painting on a hidden layer | `“NAME” is hidden. Show it in the Layers panel to paint on it` |
| Painting at 0% | `“NAME” is at 0% opacity. Turn it up in the Layers panel to paint on it` |
| Erasing on a locked layer that is not empty | `“NAME” is locked, so nothing on it can be erased. K unlocks it.` |
| Painting or erasing on an empty locked layer | `“NAME” is locked, so there is nothing on it to paint over. K unlocks it.` |
| Blending on an empty layer | `There is nothing on “NAME” to blend. The brush only mixes paint that is on one layer.` |
| Fill: open | `This place is not closed off. Close the line around it, and then fill it.` |
| Fill: too big | `This place is too big to fill at once` |
| Clearing where nothing is | `There is nothing of “NAME” here to clear` |
| Fill on a locked layer, nothing there | `“NAME” is locked, and there is nothing on it here to paint over. K unlocks it.` |
| Select on a hidden layer | `“NAME” cannot be seen. Show it in the Layers panel to move something on it.` |
| Select on a locked layer | `“NAME” is locked, so nothing on it can be moved. K unlocks it.` |
| Select on an empty layer | `There is nothing on “NAME” to select` |
| Lasso around nothing | `There is nothing of “NAME” in there. Only what is on the marked layer can be selected.` |
| Piece too big | `This is too big to move at once` |
| `S` without a stroke | `Draw a line or a shape first. Then S makes it perfect.` |
| Deleting a layer or a reference | `Deleted “NAME”. Ctrl+Z brings it back.` |
| Lock, unlock | `“NAME” is locked. Paint only goes on what is there already.` / `“NAME” is no longer locked` |
| Undo or redo, if the layer is hidden or at 0% | `“NAME” is hidden, so you may not see what changed` |
| Choosing an area | `Drag a box around what should be in the picture. Esc stops.` |
| Nothing in the area | `Nothing is drawn there. Drag a box around something, or press Esc to stop.` |
| Saved | `Saved NAME` |
| Brought back | `Brought back the drawing you had not saved` / `Brought back what you had not saved of NAME` |
| Pressing while a file is picked | `Choose a file in the other window, or press Esc to come back` |

The notes about files and the clipboard are in sections 16 and 22.

### 19.13 Undo in the app

After an undo or a redo, the hand lets go of a row, a shape, a handle, a reference and the two opacity sliders, so that it does not go on with what was undone. A reference that is gone is no longer selected. The marked layer and the selected reference scroll into sight.

### 19.14 The pointer

- **Move**: while the canvas, a panel, a layer or a reference is held; with Space; over a handle, a piece, or a reference that a click would grab.
- **Arrow**: on panels, and while something on a panel is held. **Cross**: everywhere else.
- **Ring**: a circle with the brush's reach at the present tilt, if it is at least 3 px, while painting or about to. Not over handles or a reference that a click would grab, not with the dropper, Alt or Space, not while an area is chosen. Not for Fill and Select either, unless the pen is held by its eraser end.
- **Tether**: with smoothing, a line from the pointer to the tip of the brush, once the tip is 10 px beyond the ring. `alpha = clamp((far − 10) / 20, 0, 1)`.
- A handle can be grabbed from 11 units away; the nearest one wins. While a new shape is dragged there are no handles.

---

## 20. Drawing the window

### 20.1 The window

- Before `SDL_Init(SDL_INIT_VIDEO)`: set the hints `SDL_PEN_MOUSE_EVENTS`, `SDL_PEN_TOUCH_EVENTS` and `SDL_QUIT_ON_LAST_WINDOW_CLOSE` to `0`, and the metadata `Bloodraw`, `0.1.0`, `bloodraw`.
- 1280×800, resizable, high pixel density, at least 480×320. The renderer is SDL's choice, with vsync 1. Set its draw blend mode to `SDL_BLENDMODE_BLEND`, for the dimmed window of 20.2 and the lines of 20.7. Missing cursors, vsync or least size are no errors.
- `scale` is `SDL_GetWindowDisplayScale`, clamped to 0.5..8. The size is `SDL_GetWindowSizeInPixels`. If that fails: 1280×800 at 1.
- Ask for both again at `SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED` and `SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED`.
- Title: `NAME - Bloodraw`, with ` *` after an unsaved name. Set it only when it changes.
- `SDL_StartTextInput` only while a layer is being named, `SDL_StopTextInput` after that.

### 20.2 Order

1. Clear to white, references that are behind, the canvas, references that are above.
2. The tether, the handles, the box to export, the lasso, the ring.
3. The panels: Brush, Color, Layers, References, bar.
4. While the app waits: black with alpha 110 over all, then the question.
5. The note, in the middle, its top 58 units above the bottom of the window.

Panels go to whole px. Their textures are premultiplied and drawn without filtering.

### 20.3 The canvas

All layers are first put together on one target texture, the *sheet*, which then goes to the window in one piece. Tiles that are stretched one by one show their edges.

1. `level = camera.level()`, `coarse = 2^level`, `zoom = camera.zoom * coarse`: px of the window to one of the copy.
2. The box on the canvas that is in sight: `(camera.x, camera.y)` and the size of the window by the zoom if upright; else the box around the four corners.
3. In places of the copy: `left = floor(x / coarse) − 1`, `top` the same, `w = ceil(wide / coarse) + 3`, `h` the same.
4. The sheet is at least that big. A new one is made an eighth larger than needed, so that a slow zoom does not make one each time.
5. Clear the sheet to nothing. For each layer from the lowest, if it shows: every tile that meets the box is refreshed (section 6), uploaded if its `rev` is new, and drawn at `(256 tx − left, 256 ty − top)`.
6. Draw the part of the sheet that is used, `(0, 0, w, h)`, to the window. Nearest filtering if `zoom ≥ 3`, else linear.

**Upright**: at `((left − x / coarse) zoom, (top − y / coarse) zoom)`, with size `w zoom` by `h zoom`. If `zoom` is exactly 1, round the place, so that 100% is pixel for pixel.

**Turned or mirrored**: find the middle of the box with `to_window`, and use `SDL_RenderTextureRotated` with the turn in degrees and `SDL_FLIP_HORIZONTAL` if mirrored. At zoom 1 and a whole number of quarters, round so that the corner is on a whole px; for a quarter turn the width and the height change places there.

### 20.4 Tiles on the graphics card

- Key: layer id, level, tile. Value: texture, `rev`, number of the picture that used it last.
- Textures: 256×256, `SDL_PIXELFORMAT_ABGR8888`, static, nearest, `SDL_BLENDMODE_BLEND_PREMULTIPLIED`.
- With more than 800 tiles, all that were not used in this picture are dropped. Up to 64 textures are kept for the next tiles.
- When `drawing_no` changes, all tiles and references are dropped.

### 20.5 Opacity and Multiply

- Opacity goes into the color mod **and** the alpha mod, as the pixels are premultiplied.
- **Multiply** takes two draws of each tile:
  1. with `SDL_BLENDMODE_MUL`: `rgb = src dst + dst (1 − srcA)`, alpha stays. That is right where something is below;
  2. with a mode from `SDL_ComposeCustomBlendMode`, source factor `ONE_MINUS_DST_ALPHA`, destination factor `ONE`, `ADD`, for color and alpha alike. It adds the paint where nothing is below.
- Test at the start whether the second mode can be set on a texture. SDL's software renderer refuses it. If a visible layer multiplies and the mode is missing, make each tile with `Drawing.flatten` and draw that instead. It is slow, but right.

These modes need alpha in the target. The sheet has it; the window may not.

### 20.6 References

- The original image, premultiplied by `(c a + 127) / 255`, one texture each. Drop the texture when the image is gone.
- Middle: `to_window(pose.mid)`, size `2 w zoom` by `2 h zoom`. Angle: `turn + pose.turn`, or `turn − pose.turn` if mirrored, and flipped then.
- Nearest from 3 px for a pixel of the image, else linear. Opacity as for tiles. Skip images that are out of sight.

### 20.7 Lines, handles and the ring

All of these are triangles for `SDL_RenderGeometry`, without a texture, in px.

**A line** has places across it at −1, −0.25, 0.25 and 1 px from its middle, with alpha 0, 1, 1, 0 times that of the line: three quads. A line shorter than 1 px is not drawn. A **double line** is a white one 1 px to the side of a black one, so that it shows on every color. A **ring** has the same three bands around a circle, with `clamp(int(1.6 r), 24, 360)` steps. A **disc** is a fan of 32.

| What | How |
| --- | --- |
| Tether | double line, alpha `0.6 * shows` |
| Box to export | double lines, 0.8 |
| Lasso | double lines, 0.8; from its end to its start 0.3 |
| Box of the handles | double lines, 0.45; also from the middle of the upper side to the turning handle, and from the lower side to the moving one |
| Handle | white disc of radius 4.5 units, 6.5 if the pointer is on it or it is held; around it a ring of brightness 0.15 with 0.9. The moving handle is 3.5 larger and has a cross of arrows: arms of `r − 2.5` units, tips 0.4 of that |
| Brush ring | white at `r + 1` with 0.65, black at `r` with 0.8 |

---

## 21. Mouse, pen and keys

SDL's events go through `Input`, which remembers how the pen is held. All places are multiplied by `SDL_GetWindowPixelDensity`.

### 21.1 The mouse and fingers

- Buttons 1, 2, 3 are left, middle, right. A finger comes in as a mouse with the id `SDL_TOUCH_MOUSEID`.
- While the pen holds something, ignore the mouse and all fingers.
- While the mouse holds something, ignore fingers, and the other way round.
- A finger paints like the left button until a pen was seen for the first time. From then on, a finger on the canvas moves it, as if by the middle button. Panels still work with fingers.
- The wheel goes to the last known place of the pointer. The place in the event is not used.

### 21.2 The pen

| Event | What to do |
| --- | --- |
| Proximity in | remember that there is a pen |
| Motion | `follow`. If something else holds: a finger loses it to the pen; the mouse does not, and the event is ignored |
| Axis: pressure | remember it. While the pen holds as the left button, `follow` as well: pressing harder is paint |
| Axis: tilt | remember it for this pen |
| Down | the pen takes hold, unless it does already |
| Up | `release`; the pressure is 0 again |
| Button down | if nothing is held: switch 1 or 2 takes hold, others `follow`. Ignored while the tip paints |
| Button up | `release`, if the pen holds as what that switch does (also if the tip took hold that way); else, if nothing is held, `follow` |
| Proximity out | ignore it if another pen id holds: some tablets tell this after the other end of the pen is down already. Else: `lose_hand` if the pen holds, pressure 0, the pointer leaves the window. What the mouse holds stays |

- **Taking hold** first calls `lose_hand()`, as a palm may be on the screen, and then `press`.
- **What the tip does**: with switch 1 held it is the middle button, with switch 2 `Pick`, else left.
- **Eraser**: the eraser end, or switch 3 held.
- The pressure is told apart from the place. Use the last one known, also for the event that brings the pen down.

### 21.3 Tilt

SDL tells only what changes, and does not begin again when a pen comes back. So keep both axes for each pen id for as long as the app runs.

```cpp
float unit = std::string_view(SDL_GetCurrentVideoDriver()) == "x11" ? 64.f : 1.f;   // see section 26
x = clamp(value * unit, -89, 89);                                                   // degrees, the same for y
tilt = atan(hypot(tan(x), tan(y)));                                                 // from upright, in degrees
```

### 21.4 Other events

| Event | What to do |
| --- | --- |
| Key down, key up | `App::key` with the keycode, Ctrl, Shift, Alt, and whether it repeats; `App::key_up` |
| Text input | `App::write`, which only does something while naming |
| Mouse leaves the window | the pointer is gone, unless the pen holds |
| Focus lost | Space, Ctrl, Alt and Shift count as up |
| Window close requested | `leave_for(Quit)`: asks if something is unsaved |
| `SDL_EVENT_QUIT` | the session ends: see 22.1 |

---

## 22. Main loop, file picker and clipboard

### 22.1 Beginning and end

1. Catch `SIGHUP` and do nothing. When a session ends, the terminal goes first, and the drawing still has to be put away.
2. Read a font (17.3), open the window. If one of these fails, print why to the error output and end with 1: `bloodraw: the font WHY`, or `bloodraw: cannot WHAT: WHY` with `start`, `open a window` or `draw in the window` and SDL's error.
3. The folder for rescue copies is `$XDG_STATE_HOME/bloodraw`, or `$HOME/.local/state/bloodraw`.
4. With an argument: open that file, or what was not saved of it. Without: bring back the latest rescue copy, if there is one.
5. The loop (22.2).
6. End. Close the picker, wait for the thread that copies. After a normal end nobody needs the copy: forget it. After `SDL_EVENT_QUIT` nobody could be asked: `let_go()`, then make the last copy at once, also if it is not due. It stays, and the next start brings it back.

### 22.2 The loop

```cpp
while (!over) {
    uint64_t before = std::exchange(asked, SDL_GetTicksNS());
    read_events(before, asked);                        // into SDL's queue, with the right times
    if (!something_waits() && !app.drawing.is_behind()) SDL_WaitEventTimeout(nullptr, patience()), asked = SDL_GetTicksNS();
    bool stale = something_waits() || app.is_busy();
    // All of them, before the next picture. After 30 ms the rest stays in line, and `known` is the time of the last one that was taken.
    take_events();
    if (over) break;
    bool noted = !app.note.empty(), away = app.away;
    attend_picker();                                   // its answer, and what the app wishes for
    app.tick(known);                                   // whether the hand has moved on since then is not known yet
    if (stale || noted || !app.note.empty() || app.away != away) show();
    keep_copy();                                       // section 16
}
```

On X11 SDL tells when it read an event, not when that happened. After a picture that took long, the hand would seem to have jumped, and a line that is steadied would cut its corners. So `spread()` in `input` sets the times right: nothing can have happened after SDL was asked, and what says so is spread evenly over the time since SDL was asked before. Wayland tells the times, and they stay.

`is_busy()`: a stroke is being drawn, or a layer is carried past the end of the list. `patience()` in ms:

- 0 while busy. Vsync sets the pace.
- Else the least of: 40 while a file is picked, 4 while a copy is being written or else the time until the next copy is due, the time until the note ends; each cut to whole ms, plus 1.
- −1 if none of them applies. Then the app takes no processor time at all.

### 22.3 Picking files

The picker is `zenity`, a program of its own. SDL's own dialogs are not used, because the app has to be able to stop the picker (Escape), and they offer no way to do that.

```
zenity --file-selection --title=TITLE [--save] --filename=START --file-filter=FILTER "--file-filter=All files | *"
```

| For | Title | `--save` | Filter |
| --- | --- | --- | --- |
| Open | `Open a drawing` | | `Bloodraw drawings \| *.bloodraw` |
| Save, Save as | `Save the drawing` | yes | the same |
| Export | `Export a picture` | yes | `PNG pictures \| *.png` |
| Reference | `Add a reference image` | | `Images \| *.png *.jpg *.jpeg *.webp *.bmp *.gif *.qoi *.ppm` |

(The backslashes are only for this table.)

- **Start**: the path of the drawing; for an export the same with `.png` instead of `.bloodraw`. Without a path, `~/Pictures/` to open, and `~/Pictures/Untitled.bloodraw` or `Untitled.png` in there to save or export. For a reference always `~/Pictures/`. If that folder is missing, leave it out, and leave out `--filename` if nothing is left.
- Start it without a shell, input and error output closed, and read its output without waiting. `away` is true meanwhile, and any note is cleared.
- It has answered when its output ends. The answer is the path without white space at its end. An empty one means that nothing was picked. The exit code does not matter.
- Escape in the app ends the program, which counts as nothing picked. If another picker opens, the old one is closed.
- **Endings**: Save adds `.bloodraw` and Export `.png`, but only if the name has no ending at all (`with_ending`, section 15). The picker asked about replacing only for the typed name, so if the longer name exists already: `NAME already exists. Type its whole name to replace it.`
- Not installed: `Install zenity to pick files`. Any other failure: `Could not open the file picker: WHY`.

### 22.4 What the wishes do

| Wish | What happens |
| --- | --- |
| Save | to the path of the drawing, or as Save as if there is none |
| Save as, Open, Export, Add reference | the picker, and then the work |
| Paste | 22.5 |
| Full screen | on or off |
| Stop picking | ends the picker |
| Quit | ends the loop |

Before saving or exporting, `settle()`: a stroke that is being made belongs to the drawing. Notes: `Saved NAME`, `Could not save NAME: WHY`, `Exported NAME`, `Exported NAME at 1/N of its size, as it is very big`, `Could not export NAME: WHY`, `Could not open NAME: WHY`. NAME is the file without its folders.

### 22.5 Pasting

1. The first of these types that the clipboard has: `image/png`, `image/jpeg`, `image/jpg`, `image/webp`, `image/bmp`, `image/x-bmp`, `image/gif`, `image/qoi`, `image/x-portable-pixmap`. At most 64,000,000 bytes. If it cannot be read: `Could not paste image: WHY`. The reference gets the name that section 13 gives to one without.
2. Else the first of `text/uri-list`, `text/plain;charset=utf-8`, `text/plain`, at most 65,536 bytes, that leads to at least one image. Each line that begins with `/`, `file:///` or `file://localhost/` is a path; `%XX` is decoded in the ones with `file:`. Lines that begin with `#` are skipped. All images in the list are added. Files that are no images are skipped without a word.
3. Else: `Nothing in the clipboard is an image`.

---

## 23. The script driver

`drive SCRIPT` runs the real app by a script, without a screen and without a hand, and saves what came out. It is how the two apps are compared as a whole, so build it early. Run it with `SDL_VIDEODRIVER=offscreen`.

The app gets the same SDL events as from a real hand, by `SDL_PushEvent`, and its clock is the script's. The driver does not do what the app wishes for (22.4): Ctrl+S or Ctrl+V only leave a wish, which `clock` shows. Files come and go by the commands below.

### 23.1 Commands

One on each line, words separated by blanks. Empty lines and lines that begin with `#` are skipped. Places are px of the window.

| Command | Does |
| --- | --- |
| `size W H SCALE` | must be the first line |
| `pen on [TILT]`, `pen eraser [TILT]`, `pen off` | what the next commands use; tilt to the right in degrees; at the start it is the mouse |
| `to X Y` | the pointer goes there, with pressure 0 |
| `down [BUTTON]`, `up [BUTTON]` | `middle`, `right`, or left without a word; for a pen, its tip |
| `path MS X Y X Y …` | goes through the places in so many ms, beginning where the pointer is |
| `wheel DY [DX]` | |
| `key NAME [ctrl] [shift] [alt]` | down and up. A single character, or `space tab escape enter home end left right backspace delete f11 alt shift` |
| `hold NAME`, `let NAME` | only down, only up. The event of a key that goes down carries the modifiers of its own line, and of the key itself for `shift` and `alt`; one that goes up carries none. So `key` and `let` let go of all modifiers |
| `text WORDS` | typed text |
| `wait MS` | time goes by, a picture at a time |
| `shot FILE` | the window as PNG |
| `film` | the window to the standard output, as rows of red, green and blue bytes |
| `open FILE`, `save FILE`, `ref FILE` | as if it had been picked |
| `export FILE [bare] [X0 Y0 X1 Y1]` | the same, without paper, only an area of the canvas |
| `dump FILE` | saves the drawing without the app knowing |
| `rescue FOLDER` | keeps copies there, and brings back what is there |
| `die` | ends at once, like a crash |
| `leave FILE` | ends like the session does, then dumps |
| `clock` | writes to the error output how many pictures there were since the last one, their mean and longest time, the wish, whether the drawing is unsaved, and the note |

These came later, for the trailer (`tools/trailer.py`). They reach into the app where a hand would need the panels, so they do not test those:

| Command | Does |
| --- | --- |
| `at X Y [PRESSURE]` | the pointer goes to a place of the canvas, wherever that is in the window |
| `by DX DY` | the pointer goes on by some px |
| `corner N` | the pointer goes to a corner of the box around what is taken up, 0 to 3 |
| `gone` | the pointer is outside of the window |
| `look X Y ZOOM [DEGREES]` | shows that place of the canvas in the middle below the bar |
| `brush TOOL SIZE OPACITY SMOOTH HARD FLOW` | takes a tool, 1 to 6 like the keys, and sets it |
| `library FOLDER` | the brushes come from this folder and are kept there. Without it, no script reads or writes any |
| `import FILE…` | brushes from these files, as if they had been picked. The script goes on once they are in |
| `pack FILE` | exports the brush or the set whose button for that was clicked last, as if this had been picked |
| `studio ID`, `studio new` | opens the studio with a brush of the library, or with a new one |
| `color RRGGBB` | paints with that color |
| `layer NAME`, `name NAME`, `mark NAME` | adds a layer with that name, names the marked one, marks the one with that name. One word each |

### 23.2 Time

These rules are a **must** if the numbers of 24.3 are to come out:

1. The clock begins at 1,000,000,000 ns. Vsync is off.
2. Open the window at `W` by `H`, make a picture, call `resize(W, H, SCALE)`, make a picture.
3. **A picture**: take all events, `tick(now)`, draw, present. Remember `now` as the time of the last picture.
4. **A move**: send the motion with the present time. For a pen, also its pressure and then its tilt to the right, as axis events with the same place. Then `now += 1,000,000`. If `now` is 6,944,444 or more after the last picture, make one.
5. **A button, key, wheel or text**: send it, then make a picture. The time stays.
6. **`wait`**: until the time is over, `now += 6,944,444` and a picture.
7. **`path`** has `MS` moves. For move `s` from 1: `t = s / MS * n`, with `n` ways between places, `k = min(int(t), n − 1)`, `u = t − k`. The place is on the Catmull-Rom curve through `k − 1`, `k`, `k + 1`, `k + 2`, kept inside of the list: `0.5 (2b + (c − a) u + (2a − 5b + 4c − d) u² + (3b − a − 3c + d) u³)`. The pressure is `0.9 sin(3.1416 s / MS) + 0.1`.
8. After every line, if the app is not busy, make the rescue copies that are due, and save the brushes if it is time for that.
9. For `shot` and `film`, make pictures until all strokes that the library shows are painted. The time stays.

---

## 24. Tests and reference numbers

Three layers of checks, from the inside out:

1. **Unit tests** of `paint`, `look`, `files` and `App`, without a screen (24.4).
2. **Reference numbers** of the present app (24.1 to 24.3). Equal means byte for byte.
3. **Two apps side by side**: the same script through both drivers, then compare the pixels of `dump` and `export`. Compare `shot` by eye: text and icons come from another library, so their edges may differ a little.

Compare the pixels of tiles, never the bytes of a file: another version of zstd may pack them differently.

### 24.1 Single functions

Values printed as `double` must be equal; those of `float` functions are given with the digits that tell floats apart.

| Function | Result |
| --- | --- |
| `height(0,0,11)`, `(1,0,11)`, `(5,7,23)`, `(31,31,47)` | 0.21180111, 0.68419486, 0.099251986, 0.8227523 |
| paper grain at 0, 1, 255, 256, 12345, 65535 | 0.4734901, 0.6783812, 0.6681488, 0.3881988, 0.42413938, 0.43167874 |
| `side_at` 30, 40, 45, 60 | 0, 0.25925925, 0.5, 1 |
| trail of a pen, smooth 0.25 (px, ms, rest) | 15.425, 9.625, 74.5 |
| trail of a mouse, smooth 1 | 120, 60, 250 |
| pressure of a mouse at 0, 1, 2.5, 9 px a ms, as a part of its full one | 1, 0.95181805, 0.6683948, 0.28 |
| `over(0x80402010, 0x40100804, 1)`, at 0.5, multiplied | 2688557072, 2420121616, 2688294158 |
| `over(0xffffffff, 0xff2040ff, 0.5)`, multiplied | 4287668479 |
| `on_paper(0x80402010)`, `straight` of it, `on_paper(0)` | 4290748303, 2155888672, 4294967295 |

For `Camera{10, 20, zoom 2, turn 0.5, flipped}`:

| Function | Result |
| --- | --- |
| `to_canvas(300, 200)` | −169.57993814397622, 35.84442539840681 |
| `to_window(−50, 90)` | 38.190332022256314, 180.39262329715655 |
| `lean()` | 0.5 |
| `upright(800, 600)` | x −437.430343168705, y −94.24772343728469, zoom 2 |
| `fit_of((0, 0, 3000, 1000), 1280, 752)` | x −166.66666666666674, y −479.16666666666663, zoom 0.384 |

For `Pose{mid (100, 50), w 40, h 20, turn 0.3}` with `Sides::Stop`, where the lower right corner is held at `at(40, 20)` and pulled to (170, 90):

| Pull | Result |
| --- | --- |
| Corner | mid (112.10004137277004, 61.58480165260272), w 54.98315402184449, h 27.491577010922246 |
| Corner with Shift | mid (118.84847228410128, 54.53623097551715), w 59.347181252623, h 18.763522549365234 |
| Turn from (100, 20) to (140, 30) with Shift | turn 1.308996938995747 |

`Shape::meant(path, 1)`:

| Path | Result |
| --- | --- |
| (0,0) (50,1) (100,−1) (200,3) | line (0,0)–(200,3) |
| (0,0) (100,3) (201,0) (203,60) (200,121) (90,118) (−2,120) (1,60) (2,4) | rectangle, mid (101.3930203923575, 60.44040508946282), w 100.74389564621517, h 58.480847447951206, turn 0 |
| (0,0) (40,30) (85,48) (130,50) (170,35) (200,0) | one cubic piece from (0,0) to (200,0) with the controls (57.866907436672186, 52.963851641386086) and (151.15385654322964, 78.55173473880942) |
| (100,0) (71,72) (0,101) (−70,70) (−99,0) (−71,−70) (1,−100) (72,−71) (101,−3) | circle, mid (1.0863418511037366, 0.07039814160764686), radius 95.34026053901637 |

### 24.2 Strokes, shapes, fill and pieces

**The hash**: `h = 0xcbf29ce484222325`; for each value `h = (h ^ value) * 0x100000001b3`, in `uint64_t`. The values are, for each tile by row and then column: its column and row as `uint32_t`, then its 65,536 pixels. *Alpha* is the sum of all alphas.

**The strokes**: nine touches through (40,60) (60,50) (85,48) (110,60) (130,85) (140,115) (150,140) (175,150) (210,145), 8 ms apart from 1,000,000,000 ns, at zoom 1. The first is the press. 4 ms after each touch comes `tick`, which rests and shows. Then the pen lifts. Its pressures are .2 .4 .6 .8 1 .9 .7 .5 .3; a mouse has none. Color `0x2040ff` (`0xBBGGRR`). The tools have their settings from the start (7.1). Where a size and an opacity are given, smoothing is 0.

| Stroke | Hash | Tiles | Alpha | Bounds |
| --- | --- | --- | --- | --- |
| Ink, pen | 305924594475975007 | 1 | 275616 | 38, 52, 212, 147 |
| Ink, mouse | 15991938814096054833 | 1 | 235826 | 38, 53, 213, 148 |
| Pencil, pen | 10424526758396890500 | 1 | 132715 | 39, 47, 211, 148 |
| Pencil, mouse | 17670596857097325713 | 1 | 51636 | 39, 50, 211, 147 |
| Pencil, pen, tilt 60 | 5839247281335296257 | 1 | 100876 | 36, 36, 217, 157 |
| Marker, pen | 8151073492149353948 | 1 | 1159263 | 20, 30, 230, 167 |
| Marker, mouse | 7145627749770697544 | 1 | 1117281 | 20, 31, 230, 165 |
| Airbrush, pen | 7602064288752157116 | 5 | 1001636 | −25, −22, 275, 218 |
| Airbrush, mouse | 10052437658768965185 | 5 | 1172333 | −31, −21, 276, 217 |
| A: Marker 60, opacity 1, pen | 5681413291339566951 | 1 | 4051582 | 10, 20, 240, 176 |
| Eraser, pen, over A | 11669662993198249463 | 1 | 2162892 | 10, 20, 240, 176 |
| Eraser, mouse, over A | 6551803777604082565 | 1 | 1573968 | 10, 20, 240, 176 |
| B: Marker 20, opacity 1, `0xff4020`, pen, over A | 1818370081350698560 | 1 | 4051582 | 10, 20, 240, 176 |
| Blend, pen, over B | 7346380975925391611 | 1 | 4051582 | 10, 20, 240, 176 |
| Ink 20, opacity 1, `0xff4020`, pen, over Marker 30, opacity 0.5, pen, on a locked layer | 16570469162937565615 | 1 | 937687 | 25, 35, 225, 162 |

**Shapes, fill and pieces**, with Ink of size 6 and opacity 1, color 0, zoom 1, each settled:

| What | Hash | Tiles | Alpha | Bounds |
| --- | --- | --- | --- | --- |
| Ellipse (50,50)–(250,150) | 3010717847977422829 | 1 | 741464 | 47, 47, 253, 153 |
| Curve (40,60) (90,10) (160,240) (230,120) | 4727379089170591725 | 1 | 384741 | 37, 49, 233, 159 |
| C: rectangle (50,50)–(450,350) | 11939544597353566401 | 4 | 2140028 | 47, 47, 453, 353 |
| D: C, then `fill(200, 200, 0x2040ff, (0, 0, 500, 400))` | 8252032690635772997 | 4 | 31678208 | 47, 47, 453, 353 |
| D, then all of it taken up, its Turn handle pulled from (250,0) to (400,60) with Shift | 15365921364219688389 | 7 | 31667363 | −2, −52, 502, 452 |

### 24.3 A tour through the whole app

This script uses the panels, all kinds of tools, a shape, fill, the lock, a second layer that multiplies, the lasso, tilt, and a mirrored and turned view. It was run twice through the present app, with the same result.

```
size 1280 800 1
pen on
to 300 200
down
path 400 380 260 460 200 500 340 420 480
up
pen off
to 1112 520
down
up
key 3
to 200 560
down
path 300 320 600 520 540 700 600
up
key r
to 560 180
down
path 200 860 420
up
key g
to 1159 520
down
up
to 700 300
down
up
key k
key 4
to 1230 520
down
up
to 600 260
down
path 300 720 330 840 250
up
key k
key m
to 520 140
down
path 300 900 140 900 460 520 460 530 150
up
to 710 300
down
path 200 660 380
up
key enter
key 6
to 300 230
down
path 400 420 300 500 420
up
pen on 60
key 2
to 880 560
down
path 300 960 500 1020 620
up
pen off
to 1086 594
down
up
to 1143 713
down
up
key 3
to 1183 520
down
up
to 360 300
down
path 300 560 340 760 260
up
key h
key 1
to 400 700
down
path 200 600 640 700 720
up
key ,
to 500 650
down
path 150 560 600
up
dump tour.bloodraw
export tour.png
export bare.png bare 0 0 600 400
shot tour-window.png
clock
```

| Result | Hash |
| --- | --- |
| `tour.bloodraw`: version 4, two layers, the upper one marked | |
| Layer 1: flags 1, 11 tiles, alpha 21467921 | 242681239329077231 |
| Layer 2: flags 5 (shown, Multiply), 7 tiles, alpha 2739397 | 13179786559810612440 |
| `tour.png`: 877×557, RGB | 13464299509546177750 |
| `bare.png`: 600×400, RGBA | 11895978433033968642 |

For a PNG, the values are the bytes of its unpacked pixels, row by row, as RGB or RGBA.

The camera in the file is (−1.1368683772161603e−13, 0, 1). The tiny number is what is left after mirroring and turning.

### 24.4 The unit tests

The present app has 243 tests. Their names say what must hold, so they are the list to accept the C++ version by. Port them file by file, together with the module.

**`paint/paint_tests`** (33)

- a dot of ink is round and as wide as the brush
- a line has no seams where tiles meet
- tiles left of and above the origin work like all others
- the canvas is as sharp ten million pixels out
- pressing harder makes ink wider
- a mouse draws a thinner line when it is flicked
- a click of the mouse leaves a whole dot
- a pen that taps leaves a dot as wide as it pressed
- a marker is even where its stroke crosses itself, and darker where two cross
- an eraser takes paint away, and a tile with nothing left on it goes
- an airbrush is soft, and sprays on while it is held still
- a flick far out only takes up the tiles near its line
- an airbrush fades out where its stroke ends
- smoothing takes the shaking out of a line, the more of it the more
- a smoothed line ends where the hand let go
- the line catches up with a hand that waits
- smoothing leaves a corner where it was
- thick and thin stay where the pen pressed, however far the line trails
- a quick tap of the pen leaves its whole dot with smoothing too
- a pencil shows the grain of the paper
- undo gives back every pixel, and redo makes the strokes again
- the oldest strokes can no longer be undone once the way back takes up too much room
- a new stroke does away with what could be made again
- undoing in the middle of a stroke takes that stroke back
- the smaller copies follow the canvas
- a smaller copy holds the mean of four pixels
- zooming keeps the place under the pointer
- panning moves the canvas with the hand
- each zoom shows the smallest copy that is sharp
- fitting shows the whole drawing in the middle
- a turned or mirrored view leads to the same place and back, and its middle stays put
- a mirror swaps left and right on the screen, however the canvas is turned
- turning in steps goes to whole ones, and never adds up to more than half a turn

**`paint/layer_tests`** (21)

- a new drawing has one layer, and the last layer stays
- brushes and the eraser only touch the layer that is painted on
- the layer on top hides the ones under it, as well as it may
- a tile of all layers together shows the same as they do pixel by pixel
- everything that is seen is as big as the layers together, without the hidden ones
- new layers go on top of the one that is painted on, with a name of their own
- after a layer is deleted, the one below it is painted on
- undoing goes back to the layer where the change was made
- what the hand goes on with is one step, and none if it ends where it began
- hiding a layer is no step, but worth saving
- merging two layers leaves the picture as it was
- layers only merge while both are seen, and never downwards from the lowest
- a deleted layer takes up room for as long as it can come back
- changing the layers in the middle of a stroke keeps the stroke
- whatever is done, each state of the way back is one and the same drawing
- on a locked layer every brush changes the colour of what is there, and nothing else
- shapes keep to a locked layer too, and full paint takes on the whole colour
- locking a layer is no step, but worth saving
- a layer that multiplies makes what is under it darker, and is itself where nothing is
- a tile, a pixel and merged layers agree where a layer multiplies
- a normal layer does not become a part of one that multiplies

**`paint/live_tests`** (10)

- a line that was made perfect comes back by undoing, pixel by pixel
- a perfect circle is as wide and as thick everywhere
- a shape leaves nothing behind where it is pulled away from
- a shape that rubs out only does so where it is in the end
- whatever is done to the layers, the shape stays on its own
- only the last line can be made perfect, and only on its own layer
- a circle keeps its proportions by its corners, and is stretched by its sides
- a turned form is pulled along its own sides
- the middle of a line bends it, and a curve can be made straight again
- being more regular makes squares, circles and lines that go in steps

**`paint/shape_tests`** (7)

- a shaky circle is meant to be a circle, whether its ends meet or not
- a long ellipse stays one, and keeps the way it lies
- a shaky line is straight between where it began and where it ended
- an arc and an s stay curves, but lose the shaking
- rectangles, triangles and zigzags get straight sides and sharp corners
- a closed line that is no ellipse becomes a smooth loop
- a dot is meant to be nothing, however close one looks

**`paint/smear_tests`** (6)

- blending one colour changes nothing, and is no step
- two colours mix, and get neither darker nor more see-through
- a strong brush drags paint farther than a weak one
- it makes no difference where the edges of the tiles are
- blending nothing does nothing, and dragging paint out leaves no empty tiles
- a line that was blended can still be made perfect, and taken back

**`paint/fill_tests`** (16)

- a closed box is filled into its corners, and nothing around it
- small gaps are closed, and big ones are not
- sharp corners are filled to the end
- a place without an end is not filled
- a place that is bigger than the window is filled as well
- lines can be on another layer, above or below
- what is painted takes on another colour, with soft edges
- a line that is wide here and thin there is one thing
- a strand is filled from end to end, also where it is thin, and not the one beside it
- a click into a corner fills the whole place, and does not get out through a gap
- under a thick line that is see-through, there is no rim
- a small closed place in another one is left out
- without a colour, a place is cleared
- on a locked layer, only the colour of what is there changes
- the colours of a filled place and of its tiles do not depend on where it is
- masks grow like a round spot, and flood only where they may

**`paint/lift_tests`** (13)

- taking up a piece and setting it down changes nothing
- a piece goes by whole pixels, and leaves an empty place
- there and back again is as before, and no step
- each pull is taken back by itself, and all of them are one step in the end
- turning many times blurs no more than turning once
- a quarter turn puts every pixel in its place
- a piece gets bigger and smaller, and fine lines become an even grey
- what is set down goes over what is there
- a piece can be taken away
- a line around nothing takes up nothing
- a line that crosses itself has all inside that it goes around
- however a piece is turned and stretched, it is drawn from its own pixels
- a big piece is only rough while the hand pulls at it

**`paint/reference_tests`** (5)

- reference images can be added, deleted, and undone
- reference transforms coalesce into one undo step and ignore no-ops
- reference corner pull keeps proportions unless alter is set, and never collapses
- reference hit-test and seen_pixel respect visibility, opacity, and front/behind order
- bounds ignores reference images while all_bounds includes visible ones

**`files/files_tests`** (16)

- a drawing comes back from its file as it was
- an empty drawing can be kept too
- a drawing from before there were layers opens with all of it on one
- saving and opening go through a file
- a file that was cut short or changed is refused, and never crashes
- a picture shows the drawing on white paper with a margin
- a picture shows the layers the way they are seen
- a drawing that is too big for a picture is shown smaller
- exporting writes a PNG that shows the same
- nothing drawn makes no picture
- names get an ending if they have none
- reference images round-trip in files and stay out of PNG exports
- a locked layer comes back locked, and needs a new file only while there is one
- a layer that multiplies does so in the file and in the picture too
- a picture without paper looks the same on white, and has nothing where nothing is
- a part of the canvas makes a picture of exactly that size

**`files/rescue_tests`** (15)

- a copy is what a saved file would be, and knows where the drawing belongs
- a big drawing is handed over bit by bit, and then only what changed
- copies are made only when something is new, and not too often
- a copy goes when nobody needs it
- a drawing is brought back only when its app is gone
- no app tries a drawing again that another one ended over
- files of other names in the folder are not copies
- the copy that a drawing came from stays until there is a new one
- the latest drawing comes back first, and the one of a file when that is opened
- a file that was saved once more since then is not overwritten by accident
- a damaged copy is told about, and never in the way
- when no copy can be made, that is said once
- without a folder or a name there are no copies
- unsaved rescue copies preserve reference images and drop deleted ones
- a copy has a held piece where it is now, and does not set it down

**`look/look_tests`** (10)

- a colour on the wheel is the same colour when it is read back
- greys keep the hue that was chosen
- every colour has its place in the triangle
- the corners of the triangle are the hue, white and black
- a hue is found again where the ring shows it
- a font that is no font is refused
- a font that ends too soon is refused or draws nothing, but never crashes
- letters come out with the shapes and widths the font gives them
- text that is too long ends in dots
- one pixel laid over another mixes with it

**`bloodraw/app_tests`** (68)

- the left button paints on the canvas, and not through a panel
- a stroke that goes over a panel goes on beneath it
- space and the middle button move the canvas along with the hand
- a space key that is let go outside the window does not stay down
- the wheel zooms where the pointer is, and rests at full size
- each tool keeps its own size
- each tool keeps its own smoothing
- a line is seen between the pointer and a line that trails it
- the bracket keys always change the size
- the eraser takes turns with the last brush
- colours come from the wheel
- alt and the dropper take up the colour that is seen
- colours that were painted with are at hand again
- a button counts when it is let go where it was pressed
- panels can be moved, closed and opened, and stay in the window
- panels stay at their side when the window changes its size
- panels do not cover each other where the window has room for them
- nothing on the toolbar overlaps, however narrow the window is
- a new drawing is only begun after asking about the old one
- saving first goes on only when it is saved
- while a file is picked in another window, this one waits
- closing the window while a file is picked still asks about the drawing
- not leaving after all also counts for the save that goes on
- going back to what was saved leaves nothing to save
- closing the window in the middle of a stroke asks about that stroke
- the zoom button shows full size, and then all of the drawing
- messages go away by themselves
- the pen's pressure sets the width of ink
- the other end of the pen rubs out, whatever the tool is
- the ring around the pen shows which end of it is down
- the lower switch of the pen moves the canvas, with or without the tip down
- the upper switch of the pen takes up a color, and the third one rubs out
- a switch that is pressed while the pen paints does not end the line
- a tablet that is unplugged ends the line, and the mouse does not go on with it
- the mouse does not get in the way of the pen
- fingers paint until there is a pen, and then move the canvas
- a palm on the screen does not keep the pen from painting
- a pen that lies on the tablet does not disturb the mouse
- places are told in units of the window, which has more pixels than that
- keys come through with what is held along with them
- s makes a circle perfect, also before the hand lets go
- s says so if there is nothing to make perfect
- shapes are drawn from corner to corner, and pulled by their handles
- shift makes a square, and also when it is pressed on the way
- painting goes on right inside a shape, which is done then
- a click is no shape, and leaves no colour behind
- enter and escape are done with a shape, and escape then with drawing them
- the eraser rubs freely, whatever was drawn before
- a shape that is saved halfway is not begun a second time
- a shape on a hidden layer is not drawn, and the panel keeps its handles from the hand
- a line goes where the pen is, also in a view that is turned and mirrored
- shift turns the canvas instead of moving it, and stops where it is upright
- the view does not turn under a hand that paints
- the zoom button and F set the view upright, and files never hold a turn
- a shape is as wide and as high as the hand drew it, however the canvas is turned
- exporting asks what should be in the picture
- a part of the canvas is chosen with a box, however the canvas is seen
- Esc stops choosing a part, and the hand paints again
- a tilted pencil shades with its side, and no other brush minds
- the tilt is one angle, however the pen leans, and each pen has its own
- the ring shows how wide the side of the pencil is, and a mouse has none
- a line drawn with the side of the pencil keeps that when S makes it perfect
- 6 blends, which needs paint on the layer and no colour
- G fills with the colour, and says so when it cannot
- M takes up what the hand draws a line around, and a drag inside moves it
- a piece is set down by a click beside it, by escape and by painting
- delete takes a piece away, and undoing brings it back
- it says why nothing can be selected

**`bloodraw/layers_tests`** (17)

- whoever clicks on a layer paints on it
- a hidden layer is not painted on, and the app says why
- hiding a layer has to be saved, until it is shown again
- a deleted layer comes back
- a layer goes where its row is dragged to, in one step
- undoing in the middle of a drag takes the layer out of the hand
- the slider sets the opacity of the layer, in one step
- merging puts a layer on the one below it
- all layers can be reached, however many there are
- the rows go by while a layer is carried past the end of them
- pressing a row twice gives the layer another name
- a name that is being typed can be kept in many ways, or given up
- a color is taken up the way all layers show it
- undoing what is on a hidden layer does not go by unnoticed
- a line of text is written and changed letter by letter
- K and the button lock the layer, and the app says why nothing can be erased there
- the button makes the layer multiply, and the dropper finds what is seen

**`bloodraw/refs_tests`** (6)

- pasting places and selects a reference image, opens the panel, and scales large ones to fit
- selected reference drags directly, resizes by handles, and clicking outside paints next to it
- eyedropper samples colors from reference images and delete removes with undo
- the references panel controls visibility, opacity, behind order, and closing respects dismissal
- clipboard uri list parsing decodes file paths and percent escapes
- an image that is pasted into a turned view is upright on the screen

---

## 25. Order of work

Each step ends with something that can be checked. Do not begin the next one before that.

| # | Step | Sections | Done when |
| --- | --- | --- | --- |
| 1 | Project, numbers, tiles, camera | 2 to 6 | `sheet` and camera tests pass; the numbers of 24.1 for them |
| 2 | Brushes and strokes | 7 | all 15 strokes of 24.2, with GCC and Clang |
| 3 | Layers and undo | 8 | `layer`, `paint` tests |
| 4 | The file format | 14 | the smallest files byte for byte; files of the present app open, and it opens the new ones |
| 5 | Shapes | 9, 10 | `Shape::meant` numbers, ellipse, curve and rectangle of 24.2 |
| 6 | Fill and pieces | 11, 12 | D and the turned D of 24.2 |
| 7 | References, export | 13, 15 | `reference`, `files` tests |
| 8 | Colors, icons, boards, panels | 17, 18 | `look` tests; panels beside those of the present app |
| 9 | App state | 19 | `app`, `layers`, `refs` tests, still without SDL |
| 10 | Window and script driver | 20, 21, 23 | the tour of 24.3 |
| 11 | Main loop, picker, clipboard, rescue | 16, 22 | `rescue` tests; `die` and `leave` in scripts; Ctrl+V from a browser and a file manager |
| 12 | Speed and a real hand | 1.4 | the goals of 1.4; mouse, tablet and touch screen tried on Wayland and X11 |

Steps 2, 5 and 6 are the hard ones, and they need no window. Steps 8 and 9 do not depend on 5 to 7 and can be done beside them.

---

## 26. Risks and open choices

| Risk | What to do |
| --- | --- |
| **Fused multiply-add** or `-ffast-math` changes pixels in the last bit | the flags of section 2, and the hashes of 24.2 in every test run |
| **Another libm** may round `exp`, `sin`, `pow` or `atan2` differently. The numbers were made with glibc on x86-64 | on another system, first run 24.1. If a value differs there, allow a difference of 1 in a channel instead of equal hashes |
| **Tilt on X11**: SDL's documentation says degrees, but SDL 3.4.22 gives −1 to 1 there, so 21.3 multiplies by 64. A later SDL may correct this, and tilt would then be far too strong | look at `SDL_x11pen.c` whenever SDL is updated. Or stop multiplying for a pen as soon as it has told a value above 1: that can only be degrees |
| **Custom blend modes** are missing in SDL's software renderer | the fallback of 20.5, tested once with `SDL_RENDER_DRIVER=software` |
| **zenity** may not be installed | the message of 22.3; name it as a dependency of the package |
| **PlutoVG** smooths edges in another way than the present renderer | only panels are concerned, never the canvas |
| **stb_image** has bugs with damaged files now and then, and pasted images come from anywhere | keep it up to date, check the size before unpacking (32,000,000 pixels at most), run a fuzzer over `images` and `format` |
| **Memory**: a damaged `.bloodraw` file can claim anything | every length is checked against what is left of the file before memory is taken (14) |
| **The hand**: nobody has tried the tilt of the pencil and the blending brush with a real pen yet. The numbers of 7.1 are a well-reasoned guess | try them early, and change them in both apps if they feel wrong |

**Open choices**, all without an effect on files or pixels:

- another library than PlutoVG, stb_image or doctest;
- SDL's file dialog beside zenity, for systems that have only a portal. Then Escape cannot close it;
- textures of panels in one atlas;
- `std::flat_map` or a hash map for tiles. Wherever this document says "by row, then column", the order counts;
- macOS and Windows. The present app is only for Linux. Fonts, folders, the picker and `SIGHUP` would need other ways.
