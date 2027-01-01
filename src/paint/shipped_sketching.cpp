// Pencils, charcoal, chalk and what else leaves its color on the tooth of the paper.
#include "paint/shipped.hpp"

namespace paint {

namespace {

// Most hands hold a pen about 35 degrees from upright. A pencil that widens there already would never draw a fine line.
constexpr float SHADING = 40;

// Half the pressure gives less than half the paint, so a light hand stays on top of the paper and a hard one fills its valleys.
const Bend& touch() {
    static const Bend all({{0, 0}, {0.5f, 0.42f}, {1, 1}});
    return all;
}

// The paper lies still under all strokes of a brush, so a second one makes the first one darker and does not blur it.
void on_paper(Recipe& r, float scale, Cut cut, float depth) {
    r.grain = source_of("grain-sketch-paper"), r.grain_scale = scale, r.grain_cut = cut, r.grain_depth = depth;
}

}  // namespace

Ships sketching_brushes() {
    return {
        ship("sharp-hard-pencil", "Sketching", "Sharp hard pencil", [](Recipe& r) {
            r.note = "It draws pale, fine lines for a first draft, and shades when you tilt a pen.";
            r.size = 5, r.opacity = 0.8f, r.hard = 0.5f, r.flow = 0.65f, r.spacing = 0.22f, r.glaze = Glaze::Intense;
            r.stabilization = 0.05f;
            r.pressure = touch(), r.pressure_size = 0.25f, r.pressure_flow = 0.75f, r.mouse_pressure = 1;
            r.taper_start = 1, r.taper_end = 2, r.taper_size = 0.5f, r.taper_opacity = 0.4f;
            r.tilt_from = SHADING, r.tilt_size = 5, r.tilt_opacity = 0.5f;
            on_paper(r, 0.65f, Cut::LinearBurn, 0.7f);
        }),
        ship("soft-dark-pencil", "Sketching", "Soft dark pencil", [](Recipe& r) {
            r.note = "Press for a deep black, go lightly for gray, and tilt a pen to shade.";
            r.size = 11, r.opacity = 0.95f, r.hard = 0.3f, r.flow = 0.45f, r.spacing = 0.25f, r.glaze = Glaze::Intense;
            r.stabilization = 0.05f;
            r.pressure = touch(), r.pressure_size = 0.4f, r.pressure_flow = 0.8f, r.mouse_pressure = 1;
            r.taper_start = 0.8f, r.taper_end = 1.5f, r.taper_size = 0.5f, r.taper_opacity = 0.5f;
            r.tilt_from = SHADING, r.tilt_size = 4, r.tilt_opacity = 0.4f;
            on_paper(r, 0.75f, Cut::Height, 0.5f);
        }),
        ship("side-of-a-pencil", "Sketching", "Side of a pencil", [](Recipe& r) {
            r.note = "It shades softly and broadly, and gets darker each time you go over it.";
            r.size = 70, r.opacity = 0.85f, r.flow = 0.5f, r.spacing = 0.04f, r.glaze = Glaze::Intense;
            r.tip = source_of("tip-side-of-lead"), r.angle = -45, r.upright = true, r.angle_jitter = 0.02f;
            r.pressure = touch(), r.pressure_flow = 0.75f, r.mouse_pressure = 1;
            r.taper_start = 0.2f, r.taper_end = 0.3f, r.taper_size = 0, r.taper_opacity = 0.8f;
            r.tilt_size = 1;
            on_paper(r, 1, Cut::LinearBurn, 0.75f);
        }),
        ship("waxy-color-pencil", "Sketching", "Waxy color pencil", [](Recipe& r) {
            r.note = "The paper shows through its bright color, and no two strokes have quite the same tone.";
            r.size = 12, r.opacity = 0.95f, r.hard = 0.7f, r.flow = 0.75f, r.spacing = 0.2f, r.glaze = Glaze::Intense;
            r.stabilization = 0.05f;
            r.pressure = touch(), r.pressure_size = 0.2f, r.pressure_flow = 0.7f, r.mouse_pressure = 1;
            r.taper_start = 0.6f, r.taper_end = 1, r.taper_size = 0.4f, r.taper_opacity = 0.4f;
            r.tilt_from = SHADING, r.tilt_size = 3, r.tilt_opacity = 0.4f;
            on_paper(r, 0.75f, Cut::LinearBurn, 0.75f), r.grain_brightness = 0.12f;
            r.stroke_lightness = 0.12f;
        }),
        ship("charcoal-twig", "Sketching", "Charcoal twig", [](Recipe& r) {
            r.note = "It is light and dusty, good for big shapes and the first shadows.";
            r.size = 40, r.opacity = 0.9f, r.flow = 0.6f, r.spacing = 0.05f, r.lateral_jitter = 0.04f, r.glaze = Glaze::Intense;
            r.tip = source_of("tip-charcoal"), r.rotation = 1, r.angle_jitter = 0.03f, r.flip_x = r.flip_y = true;
            r.pressure = touch(), r.pressure_size = 0.2f, r.pressure_flow = 0.8f, r.mouse_pressure = 1;
            r.taper_start = 0.5f, r.taper_end = 0.8f, r.taper_size = 0.3f, r.taper_opacity = 0.5f;
            r.tilt_size = 2;
            on_paper(r, 1, Cut::LinearBurn, 0.9f);
        }),
        ship("pressed-charcoal", "Sketching", "Pressed charcoal", [](Recipe& r) {
            r.note = "The edge of a square stick gives a deep black, wide one way and narrow the other.";
            r.size = 46, r.flow = 0.56f, r.spacing = 0.08f, r.lateral_jitter = 0.04f, r.glaze = Glaze::Intense;
            r.tip = source_of("tip-charcoal"), r.angle = 45, r.upright = true, r.angle_jitter = 0.03f;
            r.pressure = touch(), r.pressure_flow = 0.85f, r.mouse_pressure = 1;
            on_paper(r, 1, Cut::Height, 0.75f);
        }),
        ship("blackboard-chalk", "Sketching", "Blackboard chalk", [](Recipe& r) {
            r.note = "This dry, crumbly chalk looks best in a light color on a dark ground.";
            r.size = 24, r.flow = 0.8f, r.spacing = 0.12f, r.glaze = Glaze::Intense;
            r.tip = source_of("tip-chalk"), r.angle_jitter = 1;
            r.pressure = touch(), r.pressure_size = 0.15f, r.pressure_flow = 0.7f, r.mouse_pressure = 1;
            on_paper(r, 1, Cut::LinearBurn, 0.9f), r.grain_contrast = 0.3f, r.grain_brightness = 0.1f;
        }),
        ship("stubby-wax-crayon", "Sketching", "Stubby wax crayon", [](Recipe& r) {
            r.note = "Its thick wax slides over the hollows of the paper and leaves them pale.";
            r.size = 24, r.flow = 0.62f, r.spacing = 0.16f, r.glaze = Glaze::Intense;
            r.tip = source_of("tip-crayon"), r.rotation = 1, r.angle_jitter = 0.2f, r.flip_x = r.flip_y = true;
            r.pressure = touch(), r.pressure_size = 0.15f, r.pressure_flow = 0.75f, r.mouse_pressure = 1;
            r.grain = source_of("grain-rough-paper"), r.grain_scale = 0.8f, r.grain_cut = Cut::Height;
            r.grain_depth = 0.6f, r.grain_contrast = 0.2f;
            r.stroke_lightness = 0.1f;
        }),
        ship("dusty-pastel", "Sketching", "Dusty pastel", [](Recipe& r) {
            r.note = "It is soft and broad, and its color changes a little within each stroke.";
            r.size = 60, r.flow = 0.54f, r.spacing = 0.15f, r.glaze = Glaze::Intense;
            r.tip = source_of("tip-pastel"), r.rotation = 1, r.angle_jitter = 0.05f, r.flip_x = r.flip_y = true;
            r.pressure = touch(), r.pressure_flow = 0.75f, r.mouse_pressure = 1;
            on_paper(r, 1, Cut::Height, 0.5f);
            r.stamp_hue = 0.035f, r.stamp_lightness = 0.25f, r.stroke_hue = 0.02f;
        }),
    };
}

}  // namespace paint
