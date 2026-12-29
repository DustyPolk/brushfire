#include "paint/brush.hpp"

#include <algorithm>

#include "paint/numbers.hpp"

namespace paint {

// port: brushes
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
float side_at(float tilt) { return float(smoothstep(30, 60, double(tilt))); }
float widened(const Feel& f, float radius, float tilt) {
    return std::min(radius * (1.0f + (f.side - 1.0f) * side_at(tilt)), 250.0f);
}

float reach(const Brush& b, float tilt) { return widened(feel_of(b.tool), b.size * 0.5f, tilt); }

const std::array<Brush, TOOLS> FRESH = {{
    {Tool::Ink, 8, 1, 0.25f},
    {Tool::Pencil, 5, 0.9f, 0},
    {Tool::Marker, 40, 0.45f, 0},
    {Tool::Air, 160, 0.7f, 0},
    {Tool::Eraser, 40, 1, 0},
    {Tool::Blend, 60, 0.6f, 0},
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
