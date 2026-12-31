// Brushes that come with the app and leave leaves, clouds, light and the like.
#include "paint/shipped.hpp"

namespace paint {

namespace {

// A light that is pale in its middle and has the color of the paint around it. Pressure makes the paint half as dark, and the
// burnt rim takes that back.
void shine(Recipe& r) {
    r.pressure_brightness = 0.5f;
    r.mouse_pressure = 0.3f;
    r.burnt_edges = 1;
    r.burnt_tone = Tone::LinearBurn;
    r.tone = Tone::Add;
}

}  // namespace

Ships effect_brushes() {
    constexpr const char* SET = "Effects";
    return {
        ship("tree-leaves", SET, "Tree leaves", [](Recipe& r) {
            r.note = "Scatters leaves, no two bunches of quite the same color.";
            r.size = 60;
            r.tip = source_of("tip-foliage");
            r.angle_jitter = 1;
            r.flip_x = true;
            r.roundness_jitter = 0.4f;
            r.count = 4;
            r.spacing = 0.28f;
            r.lateral_jitter = 0.8f;
            r.linear_jitter = 0.4f;
            r.size_jitter = 0.5f;
            r.stamp_hue = 0.08f;
            r.stamp_lightness = 0.25f;
            r.stamp_darkness = 0.4f;
            r.stamp_second = 0.5f;
            r.pressure_size = 0.5f;
            r.mouse_pressure = 0.3f;
            r.most_size = 300;
        }),
        ship("leafy-twig", SET, "Leafy twig", [](Recipe& r) {
            r.note = "Draw a line, and it grows leaves. They get smaller toward its end.";
            r.size = 90;
            r.smooth = 0.4f;
            r.tip = source_of("tip-twig");
            r.rotation = 1;
            r.roundness_jitter = 0.35f;
            r.spacing = 0.33f;
            r.taper_start = 1;
            r.taper_end = 5;
            r.taper_size = 0.7f;
            r.stamp_hue = 0.05f;
            r.stamp_lightness = 0.15f;
            r.stamp_darkness = 0.2f;
            r.stamp_second = 0.3f;
            r.pressure_size = 0.5f;
            r.mouse_pressure = 0.3f;
            r.most_size = 300;
        }),
        ship("meadow-grass", SET, "Meadow grass", [](Recipe& r) {
            r.note = "Grass that stands upright, whichever way you go.";
            r.size = 140;
            r.tip = source_of("tip-grass");
            r.angle_jitter = 0.05f;
            r.flip_x = true;
            r.count = 2;
            r.spacing = 0.26f;
            r.lateral_jitter = 0.08f;
            r.linear_jitter = 0.13f;
            r.size_jitter = 0.5f;
            r.stamp_hue = 0.06f;
            r.stamp_lightness = 0.15f;
            r.stamp_darkness = 0.4f;
            r.stamp_second = 0.4f;
            r.pressure_size = 0.5f;
            r.mouse_pressure = 0.3f;
        }),
        ship("billowing-clouds", SET, "Billowing clouds", [](Recipe& r) {
            r.note = "Heaps of cloud with light on top. Try white on a blue sky.";
            r.size = 220;
            r.tip = source_of("tip-cloud");
            r.angle_jitter = 0.04f;
            r.flip_x = true;
            r.roundness_jitter = 0.5f;
            r.spacing = 0.3f;
            r.lateral_jitter = 0.2f;
            r.size_jitter = 0.6f;
            r.glaze = Glaze::Light;
        }),
        ship("rising-smoke", SET, "Rising smoke", [](Recipe& r) {
            r.note = "Draw up from the fire. The smoke spreads out and fades.";
            r.size = 160;
            r.tip = source_of("tip-smoke");
            r.angle_jitter = 1;
            r.flip_x = true;
            r.spacing = 0.1f;
            r.lateral_jitter = 0.12f;
            r.size_jitter = 0.4f;
            r.flow = 0.25f;
            r.glaze = Glaze::Intense;
            r.taper_start = 6;
            r.taper_size = 0.85f;
            r.fall_off = 0.5f;
            r.pressure_flow = 0.5f;
            r.mouse_pressure = 0.3f;
        }),
        ship("falling-snow", SET, "Falling snow", [](Recipe& r) {
            r.note = "Flakes near and far.";
            r.size = 200;
            r.tip = source_of("tip-snow");
            r.angle_jitter = 1;
            r.spacing = 0.5f;
            r.lateral_jitter = 0.3f;
            r.size_jitter = 0.4f;
            r.opacity_jitter = 0.3f;
            r.pressure_size = 0.5f;
            r.mouse_pressure = 0.3f;
        }),
        ship("twinkling-stars", SET, "Twinkling stars", [](Recipe& r) {
            r.note = "Small and big stars. They add light to what is there.";
            shine(r);
            r.size = 80;
            r.tip = source_of("tip-sparkle");
            r.spacing = 0.55f;
            r.lateral_jitter = 1.1f;
            r.linear_jitter = 0.5f;
            r.size_jitter = 0.85f;
            r.pressure_size = 0.5f;
        }),
        ship("neon-light", SET, "Neon light", [](Recipe& r) {
            r.note = "A tube of light with a glow around it. Best on a dark ground.";
            shine(r);
            r.size = 70;
            r.smooth = 0.4f;
            r.tip = source_of("tip-glow");
            r.spacing = 0.03f;
            r.glaze = Glaze::Intense;
        }),
        ship("soft-glow", SET, "Soft glow", [](Recipe& r) {
            r.note = "Light in the air. Go over a place again, and it gets brighter.";
            r.size = 200;
            r.hard = 0;
            r.spacing = 0.06f;
            r.flow = 0.06f;
            r.glaze = Glaze::Intense;
            r.tone = Tone::Add;
            r.pressure_flow = 0.6f;
            r.mouse_pressure = 1;
        }),
        ship("distant-lights", SET, "Distant lights", [](Recipe& r) {
            r.note = "Lamps far away and out of focus. Best on a dark ground.";
            r.size = 90;
            r.tip = source_of("tip-light-disc");
            r.spacing = 0.6f;
            r.lateral_jitter = 1;
            r.linear_jitter = 0.4f;
            r.size_jitter = 0.75f;
            r.opacity_jitter = 0.6f;
            r.stamp_hue = 0.08f;
            r.stamp_lightness = 0.15f;
            r.stamp_second = 0.3f;
            r.tone = Tone::Add;
            r.pressure_size = 0.5f;
            r.mouse_pressure = 0.3f;
        }),
        ship("stitches", SET, "Stitches", [](Recipe& r) {
            r.note = "A seam along the line.";
            r.size = 36;
            r.smooth = 0.4f;
            r.tip = source_of("tip-stitches");
            r.rotation = 1;
            r.spacing = 1.25f;
        }),
        ship("long-crack", SET, "Long crack", [](Recipe& r) {
            r.note = "A crack that goes where you draw. White on a dark sky, it is lightning.";
            r.size = 150;
            r.smooth = 0.2f;
            r.tip = source_of("tip-crack-line");
            r.rotation = 1;
            r.flip_x = true;
            r.flip_y = true;
            r.roundness_jitter = 0.65f;
            r.spacing = 0.43f;
            r.pressure_size = 0.5f;
            r.mouse_pressure = 0.3f;
        }),
    };
}

}  // namespace paint
