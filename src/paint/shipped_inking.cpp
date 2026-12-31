// Pens and ink that come with the app.
#include "paint/shipped.hpp"

namespace paint {

// Lines are steadied by the mean of where the hand was, and some by a short rope. `smooth` would trail so far behind a quick
// hand that small letters and circles came out much too small.
//
// Ink that breaks up is solid or not there at all, which is what `threshold` is for. The grain opens gaps where a stamp leaves
// only a bit more paint than what is cut away, as with a light or fast hand.
Ships inking_brushes() {
    return {
        ship("fine-line-pen", "Inking", "Fine line pen", [](Recipe& r) {
            r.note = "It keeps the same width all the way, for outlines, plans and small writing.";
            r.size = 4;
            r.stabilization = 0.05f, r.motion_filtering = 0.05f;
        }),
        ship("springy-nib", "Inking", "Springy nib", [](Recipe& r) {
            r.note = "Go fast or lightly for a thin line, and slow down or press for a thick one.";
            r.size = 10, r.spacing = 0.04f;
            r.stabilization = 0.06f;
            r.pressure = Bend({{0, 0.05f}, {0.4f, 0.2f}, {0.7f, 0.55f}, {0.92f, 1}});
            r.pressure_size = 1, r.mouse_pressure = 1;
            r.taper_start = 1.5f, r.taper_end = 3, r.taper_tip = 0.25f;
        }),
        ship("pointed-brush", "Inking", "Pointed brush", [](Recipe& r) {
            r.note = "One stroke makes a leaf, a lock of hair or a fold, with a fine point at both ends.";
            r.size = 24, r.spacing = 0.03f;
            r.stabilization = 0.06f;
            r.pressure = Bend({{0, 0.08f}, {0.5f, 0.4f}, {0.95f, 1}});
            r.pressure_size = 1, r.mouse_pressure = 1;
            r.taper_start = 1.5f, r.taper_end = 4, r.taper_tip = 0.2f;
        }),
        ship("dry-brush-pen", "Inking", "Dry brush pen", [](Recipe& r) {
            r.note = "It runs out of ink in a fast or light stroke, and the hairs leave gaps.";
            r.size = 28, r.hard = 0.8f, r.flow = 0.8f, r.spacing = 0.04f, r.glaze = Glaze::Light;
            r.stabilization = 0.06f;
            r.pressure = Bend({{0, 0}, {0.45f, 0.3f}, {0.9f, 1}});
            r.pressure_size = 0.45f, r.pressure_opacity = 0.6f, r.mouse_pressure = 1;
            r.taper_start = 0.8f, r.taper_end = 2.5f, r.taper_size = 0.4f, r.taper_opacity = 1;
            r.grain = source_of("grain-bristles"), r.grain_moves = true, r.grain_rotation = 1, r.grain_zoom = 0.6f, r.grain_scale = 1.2f;
            r.grain_movement = 0.3f, r.grain_brightness = 0.12f, r.grain_contrast = 0.25f;
            r.threshold = 0.25f;
        }),
        ship("scratchy-nib", "Inking", "Scratchy nib", [](Recipe& r) {
            r.note = "Its worn nib catches on rough paper, so the edges of a line are never quite clean.";
            r.size = 10, r.most_size = 200, r.hard = 0.1f, r.flow = 0.7f, r.spacing = 0.06f, r.glaze = Glaze::Light;
            r.stabilization = 0.06f;
            r.pressure = Bend({{0, 0}, {0.4f, 0.45f}, {0.9f, 1}});
            r.pressure_size = 0.5f, r.pressure_opacity = 0.15f, r.mouse_pressure = 1;
            r.taper_start = 1, r.taper_end = 2;
            r.grain = source_of("grain-rough-paper"), r.grain_cut = Cut::LinearBurn, r.grain_depth = 0.28f, r.grain_contrast = 0.6f;
            r.grain_scale = 4, r.grain_zoom = 0.9f;
            r.threshold = 0.25f;
        }),
        ship("slanted-nib", "Inking", "Slanted nib", [](Recipe& r) {
            r.note = "The flat nib draws thin one way and thick the other, as old scripts need it.";
            r.size = 26, r.spacing = 0.015f;
            r.stabilization = 0.06f;
            r.tip = source_of("tip-flat-nib"), r.angle = 50, r.upright = true, r.turned_by = Turner::Twist;
        }),
        ship("steady-lettering", "Inking", "Steady lettering", [](Recipe& r) {
            r.note = "It takes the shaking out of your hand and draws thin strokes up and thick ones down.";
            r.size = 22, r.spacing = 0.03f;
            r.stabilization = 0.06f, r.motion_filtering = 0.18f;
            r.tip = source_of("tip-oval-nib"), r.angle = 35, r.upright = true, r.turned_by = Turner::Twist;
            r.pressure_size = 0.5f, r.mouse_pressure = 0.5f;
            r.taper_start = 0.8f, r.taper_end = 1.2f;
        }),
        ship("chisel-felt-tip", "Inking", "Chisel felt tip", [](Recipe& r) {
            r.note = "The ink of this broad felt pen lies evenly and gets darker where strokes cross.";
            r.size = 34, r.opacity = 0.85f, r.spacing = 0.04f, r.tone = Tone::Multiply;
            r.stabilization = 0.06f;
            r.tip = source_of("tip-chisel"), r.angle = 45, r.upright = true, r.turned_by = Turner::Twist;
            r.burnt_edges = 0.6f;
        }),
        ship("everyday-ballpoint", "Inking", "Everyday ballpoint", [](Recipe& r) {
            r.note = "A light hand leaves pale lines, and layers of hatching make the shadows.";
            r.size = 3, r.most_size = 60, r.opacity = 0.9f, r.spacing = 0.12f;
            r.stabilization = 0.05f;
            r.pressure_opacity = 0.65f, r.pressure_size = 0.2f, r.mouse_pressure = 0.8f;
            r.taper_start = 1, r.taper_end = 2, r.taper_size = 0.3f, r.taper_opacity = 0.5f;
            r.grain = source_of("grain-fine-noise"), r.grain_cut = Cut::Height, r.grain_depth = 0.3f;
            r.opacity_jitter = 0.18f;
        }),
    };
}

}  // namespace paint
