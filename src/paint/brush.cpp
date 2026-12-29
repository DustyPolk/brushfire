#include "paint/brush.hpp"

#include <algorithm>

#include "paint/numbers.hpp"
#include "paint/tip.hpp"

namespace paint {

// port: brushes
Feel feel_of(Tool t) {
    switch (t) {
        case Tool::Ink:    return {.least_width = 0};
        case Tool::Pencil: return {.least_width = 0.7f, .least_opacity = 0.25f, .grain = 0.8f, .side = 7, .fades = 0.55f};
        case Tool::Marker: return {};
        case Tool::Air:    return {.gap = 0.1f, .least_flow = 0, .builds = true};
        case Tool::Eraser: return {.least_width = 0.4f};
        case Tool::Blend:  return {.gap = 0.05f, .least_opacity = 0.3f, .blends = true};
    }
    return {};
}
float side_at(float tilt) { return float(smoothstep(30, 60, double(tilt))); }
float widened(const Feel& f, float radius, float tilt) {
    return std::min(radius * (1.0f + (f.side - 1.0f) * side_at(tilt)), 250.0f);
}

float reach(const Brush& b, float tilt) { return tip_of(widened(feel_of(b.tool), b.size * 0.5f, tilt), b.hard).half; }

const std::array<Brush, TOOLS> FRESH = {{
    {Tool::Ink, 8, 1, 0.1f, 1, 1},
    {Tool::Pencil, 5, 0.9f, 0.1f, 0.3f, 1},
    {Tool::Marker, 40, 0.45f, 0.1f, 1, 1},
    {Tool::Air, 160, 1, 0.1f, 0, 0.1f},
    {Tool::Eraser, 40, 1, 0.1f, 1, 1},
    {Tool::Blend, 60, 0.5f, 0, 0, 1},
}};

const char* name_of(Tool t) {
    switch (t) {
        case Tool::Ink: return "Ink";
        case Tool::Pencil: return "Pencil";
        case Tool::Marker: return "Marker";
        case Tool::Air: return "Airbrush";
        case Tool::Eraser: return "Eraser";
        case Tool::Blend: return "Blend";
    }
    return "";
}

}  // namespace paint
