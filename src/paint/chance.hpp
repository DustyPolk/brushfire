// Chance that comes out the same every time: a number for each stamp of a stroke, and for each thing that is up to it. So
// a stroke is the same whether it was painted ahead of the hand or not, and in whatever order its stamps are laid.
#pragma once

#include <cstdint>

namespace paint {

// New ones go to the end, or old strokes would come out differently.
enum class Luck : uint32_t {
    Gap, Across, Along, Angle, Count, FlipX, FlipY, Height, Width, Depth, Size, Opacity, Hue, Saturation, Lightness, Darkness, Second, Blur, Water,
    // These are drawn once for a stroke, with stamp 0.
    StartAngle, OffsetX, OffsetY, StrokeHue, StrokeSaturation, StrokeLightness, StrokeDarkness, StrokeSecond,
};

// From 0 up to but not including 1, evenly. `seed` is that of the stroke.
inline float chance(uint32_t seed, uint32_t stamp, Luck what) {
    uint32_t h = seed * 0xc2b2ae3du + stamp * 0x9e3779b1u + uint32_t(what) * 0x85ebca77u;
    h = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h = (h ^ (h >> 12)) * 0x297a2d39u;
    h ^= h >> 15;
    return float(h >> 8) * (1.0f / 16777216.0f);
}
// The same from -1 to 1.
inline float sway(uint32_t seed, uint32_t stamp, Luck what) { return 2 * chance(seed, stamp, what) - 1; }

}  // namespace paint
