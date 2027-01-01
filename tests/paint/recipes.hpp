// Brushes for the tests that use what a recipe can hold.
#pragma once

#include <cmath>
#include <memory>
#include <vector>

#include "paint/brush.hpp"
#include "paint/chance.hpp"
#include "paint/recipe.hpp"

namespace recipes {

using namespace paint;

// A picture of what `f` gives for its places, which go from -1 to 1 both ways.
template <class F> Picture picture(int w, int h, F f) {
    std::vector<uint8_t> pixels;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) pixels.push_back(uint8_t(255 * f((x + 0.5) / w * 2 - 1, (y + 0.5) / h * 2 - 1)));
    return std::make_shared<const Gray>(w, h, std::move(pixels), "Test");
}

inline const Picture SQUARE = picture(32, 32, [](double, double) { return 1.0; });
// Brighter to its right end and with a dark corner, so that it looks different however it is turned or mirrored.
inline const Picture BLOT = picture(48, 48, [](double x, double y) { return std::hypot(x, y) > 0.95 || (x < 0 && y < 0) ? 0.0 : 0.6 + 0.4 * x; });
inline const Picture GRAIN = picture(64, 32, [](double x, double y) {
    return double(chance(uint32_t(int(x * 16 + 16)), uint32_t(int(y * 8 + 8)), Luck::Size));
});

// A bit of everything: tapers, all kinds of jitter, a turning tip, a moving grain, colors of its own, a second brush, both edges.
inline Recipe everything() {
    Recipe second;
    second.spacing = 0.2f, second.lateral_jitter = 0.4f, second.size_jitter = 0.5f, second.flow = 0.7f;
    second.grain = GRAIN;
    Recipe r;
    r.spacing = 0.12f, r.spacing_jitter = 0.4f, r.lateral_jitter = 0.3f, r.linear_jitter = 0.2f, r.fall_off = 0.1f;
    r.taper_start = 2, r.taper_end = 3, r.taper_opacity = 0.3f;
    r.tip = BLOT, r.rotation = 0.8f, r.angle = 20, r.roundness = 0.7f, r.angle_jitter = 0.2f, r.randomized = true;
    r.count = 2, r.count_jitter = 0.5f, r.flip_x = r.flip_y = true;
    r.pressure_roundness = 0.2f, r.tilt_roundness = 0.3f, r.roundness_jitter = 0.2f, r.width_jitter = 0.2f;
    r.grain = GRAIN, r.grain_moves = true, r.grain_movement = 0.6f, r.grain_zoom = 0.5f, r.grain_rotation = 0.5f, r.grain_depth = 0.8f;
    r.grain_depth_least = 0.2f, r.grain_depth_pressure = 0.4f, r.grain_depth_tilt = 0.3f, r.grain_depth_jitter = 0.3f;
    r.glaze = Glaze::Intense, r.flow = 0.8f, r.wet_edges = 0.3f, r.burnt_edges = 0.4f, r.threshold = 0.1f, r.paper = 0.2f, r.tone = Tone::Multiply;
    r.stamp_hue = 0.2f, r.stamp_saturation = 0.3f, r.stamp_lightness = 0.2f, r.stamp_darkness = 0.2f, r.stamp_second = 0.4f;
    r.stroke_hue = 0.1f, r.stroke_saturation = 0.2f, r.stroke_lightness = 0.1f, r.stroke_darkness = 0.1f, r.stroke_second = 0.2f;
    r.pressure_hue = 0.1f, r.pressure_saturation = 0.3f, r.pressure_brightness = 0.2f, r.pressure_second = 0.2f;
    r.tilt_hue = 0.1f, r.tilt_saturation = 0.2f, r.tilt_brightness = -0.2f, r.tilt_second = 0.2f;
    r.speed_size = 0.3f, r.speed_opacity = 0.2f, r.speed_spacing = 0.3f, r.size_jitter = 0.3f, r.opacity_jitter = 0.3f;
    r.pressure_size = 0.6f, r.pressure_opacity = 0.4f, r.pressure_flow = 0.3f, r.pressure_bleed = 0.3f;
    r.tilt_size = 0.5f, r.tilt_opacity = 0.2f, r.tilt_bleed = 0.2f, r.tilt_from = 10;
    r.second = std::make_shared<const Recipe>(second), r.second_size = 1.5f, r.second_cut = Cut::Height;
    return r;
}

// The same with wet paint. The second brush and the paper leave more of it, or there would be hardly anything to see.
inline Recipe everything_wet() {
    Recipe r = everything();
    r.glaze = Glaze::UniformBlending, r.second_cut = Cut::Multiply, r.paper = 0.8f;
    r.dilution = 0.2f, r.charge = 0.6f, r.attack = 0.8f, r.pull = 0.6f, r.grade = 0.3f, r.blur = 0.3f, r.blur_jitter = 0.4f, r.wetness_jitter = 0.4f;
    return r;
}

// And one that blends with its own tip.
inline Recipe blended() {
    Recipe r = everything_wet();
    r.does = Does::Blend;
    return r;
}

inline Brush held(const Recipe& r, float size) {
    Brush b = fresh(std::make_shared<const Recipe>(r));
    b.size = size;
    return b;
}

}  // namespace recipes
