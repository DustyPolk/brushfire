#include "paint/brush.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "paint/numbers.hpp"
#include "paint/tip.hpp"

namespace paint {

namespace {

// port: brushes
Recipe recipe_of(Tool t) {
    Recipe r;
    r.smooth = 0.1f;
    r.spacing = 0.25f;
    switch (t) {
        case Tool::Ink:
            r.name = "Ink";
            r.size = 8;
            r.pressure_size = 1;
            break;
        case Tool::Pencil:
            r.name = "Pencil";
            r.size = 5, r.opacity = 0.9f, r.hard = 0.3f;
            r.pressure_size = 0.3f, r.pressure_opacity = 0.75f;
            r.paper = 0.8f;
            r.tilt_size = 6, r.tilt_opacity = 0.55f;
            break;
        case Tool::Marker:
            r.name = "Marker";
            r.size = 40, r.opacity = 0.45f;
            break;
        case Tool::Air:
            r.name = "Airbrush";
            r.size = 160, r.hard = 0, r.flow = 0.1f;
            r.spacing = 0.1f, r.sprays = true;
            r.pressure_flow = 1;
            break;
        case Tool::Eraser:
            r.name = "Eraser";
            r.size = 40;
            r.pressure_size = 0.6f;
            r.does = Does::Erase;
            break;
        case Tool::Blend:
            r.name = "Blend";
            r.size = 60, r.opacity = 0.5f, r.smooth = 0, r.hard = 0;
            r.spacing = 0.05f;
            r.pressure_opacity = 0.7f;
            r.does = Does::Blend;
            break;
    }
    return r;
}

}  // namespace

const Make& basic(Tool t) {
    static const std::array<Make, TOOLS> all = [] {
        std::array<Make, TOOLS> out;
        for (int i = 0; i < TOOLS; i++) out[size_t(i)] = std::make_shared<const Recipe>(recipe_of(Tool(i)));
        return out;
    }();
    return all[size_t(t)];
}

Brush fresh(const Make& make) {
    const Recipe& r = *make;
    return {make, std::max(std::min(r.size, r.most_size), r.least_size), std::max(std::min(r.opacity, r.most_opacity), r.least_opacity), r.smooth, r.hard, r.flow};
}

const std::array<Brush, TOOLS> FRESH = {fresh(basic(Tool::Ink)), fresh(basic(Tool::Pencil)), fresh(basic(Tool::Marker)),
                                        fresh(basic(Tool::Air)), fresh(basic(Tool::Eraser)), fresh(basic(Tool::Blend))};

float swayed(float amount, float x) {
    // An amount is a decimal number, so what it leaves is one too: 0.4 and not 0.39999998.
    const float least = float(1 - std::round(double(std::abs(amount)) * 1e6) / 1e6);
    return least + (1 - least) * (amount < 0 ? 1 - x : x);
}

float lean_of(const Recipe& r, float tilt) { return float(smoothstep(double(r.tilt_from), double(r.tilt_from) + 30, double(tilt))); }
float widened(const Recipe& r, float radius, float tilt) { return std::min(radius * (1.0f + r.tilt_size * lean_of(r, tilt)), 250.0f); }

float reach(const Brush& b, float tilt) {
    const float radius = widened(*b.make, b.size * 0.5f, tilt);
    return b.make->tip ? radius * b.make->tip->reach() : tip_of(radius, b.hard).half;
}

bool has_finger(const Recipe& r) {
    if (r.does != Does::Blend || r.spacing != FINGER || r.tip || r.grain || r.second || r.flow < 1 || r.roundness < 1 || r.count > 1) return false;
    const std::initializer_list<float> amounts = {
        r.pressure_size, r.tilt_size, r.speed_size, r.size_jitter, r.taper_start, r.taper_end, r.lateral_jitter, r.linear_jitter,
        r.pressure_roundness, r.tilt_roundness, r.roundness_jitter, r.width_jitter,
        r.pressure_flow, r.pressure_bleed, r.tilt_bleed, r.paper, r.threshold,
    };
    return std::all_of(amounts.begin(), amounts.end(), [](float v) { return v == 0; });
}

}  // namespace paint
