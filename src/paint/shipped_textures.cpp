// Textures that come with the app, to lay over an area.
#include "paint/shipped.hpp"

namespace paint {

Ships texture_brushes() {
    constexpr const char* SET = "Textures";
    return {
        ship("canvas-weave", SET, "Canvas weave", [](Recipe& r) {
            r.note = "Rubs the weave of a cloth through the paint.";
            r.size = 140;
            r.hard = 0.2f;
            r.spacing = 0.12f;
            r.flow = 0.6f;
            r.glaze = Glaze::Intense;
            r.grain = source_of("grain-canvas");
            r.grain_cut = Cut::LinearBurn;
            r.grain_scale = 0.6f;
            r.grain_contrast = 0.45f;
            r.pressure_opacity = 0.6f;
            r.mouse_pressure = 1;
        }),
        ship("stucco-wall", SET, "Stucco wall", [](Recipe& r) {
            r.note = "A wall that a trowel has gone over.";
            r.size = 180;
            r.hard = 0.2f;
            r.spacing = 0.12f;
            r.flow = 0.5f;
            r.glaze = Glaze::Intense;
            r.grain = source_of("grain-plaster");
            r.grain_cut = Cut::LinearBurn;
            r.grain_brightness = 0.2f;
            r.grain_contrast = 0.4f;
            r.pressure_opacity = 0.5f;
            r.mouse_pressure = 1;
        }),
        ship("cobblestones", SET, "Cobblestones", [](Recipe& r) {
            r.note = "Paves the ground with round stones.";
            r.size = 180;
            r.hard = 0.4f;
            r.spacing = 0.12f;
            r.flow = 0.6f;
            r.grain = source_of("grain-cobblestones");
            r.grain_cut = Cut::LinearBurn;
            r.grain_scale = 0.8f;
            r.grain_brightness = 0.15f;
            r.grain_contrast = 0.2f;
        }),
        ship("wood-plank", SET, "Wood plank", [](Recipe& r) {
            r.note = "Each stroke is a plank, and its grain follows the stroke.";
            r.size = 110;
            r.smooth = 0.3f;
            r.tip = source_of("tip-square");
            r.rotation = 1;
            r.angle = 90;
            r.roundness = 0.1f;
            r.spacing = 0.12f;
            r.glaze = Glaze::Light;
            r.grain = source_of("grain-knotty-wood");
            r.grain_moves = true;
            r.grain_movement = 0.6f;
            r.grain_rotation = 1;
            r.grain_scale = 1.5f;
            r.grain_zoom = 0.85f;
            r.grain_inverted = true;
            r.grain_depth = 0.45f;
            r.burnt_edges = 0.3f;
            r.stroke_darkness = 0.2f;
            r.stroke_lightness = 0.2f;
            r.most_size = 300;
        }),
        ship("sea-sponge", SET, "Sea sponge", [](Recipe& r) {
            r.note = "Dabs of a sponge, each turned another way.";
            r.size = 130;
            r.tip = source_of("tip-sponge");
            r.angle_jitter = 1;
            r.flip_x = true;
            r.spacing = 0.35f;
            r.size_jitter = 0.3f;
            r.lateral_jitter = 0.2f;
            r.flow = 0.9f;
            r.pressure_flow = 0.5f;
            r.mouse_pressure = 1;
            r.stamp_darkness = 0.25f;
            r.stamp_lightness = 0.25f;
        }),
        ship("halftone-dots", SET, "Halftone dots", [](Recipe& r) {
            r.note = "Dots in even rows. Go over a place again in one stroke, and they grow.";
            r.size = 160;
            r.hard = 0;
            r.spacing = 0.12f;
            r.flow = 0.2f;
            r.glaze = Glaze::Intense;
            r.grain = source_of("grain-halftone");
            r.grain_cut = Cut::HardMix;
            r.grain_scale = 0.6f;
            r.pressure_opacity = 0.6f;
            r.mouse_pressure = 1;
        }),
        ship("cross-hatching", SET, "Cross-hatching", [](Recipe& r) {
            r.note = "Shades with lines of a pen. Go over it again in one stroke, and more of them cross.";
            r.size = 160;
            r.hard = 0;
            r.spacing = 0.12f;
            r.flow = 0.2f;
            r.glaze = Glaze::Intense;
            r.grain = source_of("grain-crossed-lines");
            r.grain_cut = Cut::HardMix;
            r.pressure_opacity = 0.6f;
            r.mouse_pressure = 1;
        }),
    };
}

}  // namespace paint
