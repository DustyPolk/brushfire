// Brushes for paint that come with the app.
#include "paint/shipped.hpp"

namespace paint {

namespace {

// Streaks that go along with the stroke, as the hairs of a brush leave them. A larger brush has thicker hairs.
void hairs(Recipe& r, float scale, Cut cut, float depth) {
    r.grain = source_of("grain-bristles");
    r.grain_moves = true;
    r.grain_rotation = 1;
    r.grain_scale = scale;
    r.grain_zoom = 1;
    r.grain_cut = cut;
    r.grain_depth = depth;
}

}  // namespace

Ships painting_brushes() {
    const char* const SET = "Painting";
    return {
        ship("round-bristle", SET, "Round bristle", [](Recipe& r) {
            r.note = "A light or fast hand leaves streaks, and a slow and firm one covers.";
            r.size = 56;
            r.smooth = 0.08f;
            r.spacing = 0.03f;
            r.tip = source_of("tip-oval-bristles");
            r.rotation = 1;
            hairs(r, 7, Cut::Height, 0.6f);
            r.grain_depth_pressure = -0.5f;
            r.glaze = Glaze::Light;
            r.pressure_size = 0.35f;
            r.pressure_bleed = 0.85f;
            r.mouse_pressure = 1;
        }),
        ship("flat-bristle", SET, "Flat bristle", [](Recipe& r) {
            r.note = "A flat brush with square ends, for planes, walls and wide strokes.";
            r.size = 80;
            r.smooth = 0.08f;
            r.spacing = 0.03f;
            r.tip = source_of("tip-flat-bristles");
            r.rotation = 1;
            hairs(r, 6, Cut::Multiply, 0.5f);
            r.glaze = Glaze::Light;
            r.stroke_hue = 0.02f;
            r.stroke_lightness = 0.08f;
            r.pressure_bleed = 0.85f;
            r.mouse_pressure = 1;
        }),
        ship("fan-brush", SET, "Fan brush", [](Recipe& r) {
            r.note = "Many fine lines at once, for hair, grass and water.";
            r.size = 100;
            r.smooth = 0.1f;
            r.spacing = 0.02f;
            r.tip = source_of("tip-fan");
            r.rotation = 1;
            hairs(r, 2.5f, Cut::Height, 0.6f);
            r.glaze = Glaze::Light;
            r.pressure_bleed = 0.8f;
            r.mouse_pressure = 1;
        }),
        ship("half-dry-brush", SET, "Half-dry brush", [](Recipe& r) {
            r.note = "Little paint on rough paper, and it runs out along the stroke.";
            r.size = 90;
            r.smooth = 0.08f;
            r.spacing = 0.03f;
            r.fall_off = 0.3f;
            r.tip = source_of("tip-dry-brush");
            r.rotation = 1;
            r.grain = source_of("grain-rough-paper");
            r.grain_scale = 0.95f;
            r.grain_zoom = 0.6f;
            r.grain_depth = 0.85f;
            r.grain_cut = Cut::Height;
            r.glaze = Glaze::Light;
            r.pressure_opacity = 0.7f;
            r.pressure_bleed = 0.6f;
            r.mouse_pressure = 1;
        }),
        ship("matte-gouache", SET, "Matte gouache", [](Recipe& r) {
            r.note = "Covers evenly in just your color, and gets dry where the stroke ends.";
            r.size = 60;
            r.smooth = 0.08f;
            r.spacing = 0.03f;
            r.tip = source_of("tip-gouache");
            r.rotation = 1;
            hairs(r, 4, Cut::ColorBurn, 0.5f);
            r.glaze = Glaze::Light;
            r.pressure = Bend({{0, 0.3f}, {0.5f, 0.9f}, {1, 1}});
            r.pressure_size = 0.5f;
            r.mouse_pressure = 1;
        }),
        ship("palette-knife", SET, "Palette knife", [](Recipe& r) {
            r.note = "Lays on slabs of paint with sharp edges, and a light hand scratches more.";
            r.size = 90;
            r.smooth = 0.12f;
            r.spacing = 0.012f;
            r.tip = source_of("tip-palette-knife");
            r.rotation = 1;
            r.grain = source_of("grain-wood");
            r.grain_moves = true;
            r.grain_rotation = 1;
            r.grain_depth_pressure = -0.4f;
            r.grain_cut = Cut::Height;
            r.grain_brightness = -0.18f;
            r.glaze = Glaze::Light;
            r.burnt_edges = 0.25f;
            r.stroke_hue = 0.03f;
            r.stroke_lightness = 0.15f;
            r.mouse_pressure = 1;
        }),
        ship("broken-color", SET, "Broken color", [](Recipe& r) {
            r.note = "Loose dabs, each in a color of its own that is close to yours.";
            r.size = 48;
            r.spacing = 0.45f;
            r.lateral_jitter = 0.6f;
            r.linear_jitter = 0.3f;
            r.tip = source_of("tip-dry-ink");
            r.rotation = 1;
            r.roundness = 0.5f;
            r.angle_jitter = 0.18f;
            r.count = 2;
            r.stamp_hue = 0.07f;
            r.stamp_saturation = 0.2f;
            r.stamp_lightness = 0.25f;
            r.stamp_darkness = 0.1f;
            r.size_jitter = 0.4f;
            r.pressure_size = 0.5f;
            r.mouse_pressure = 1;
        }),
        ship("thin-glaze", SET, "Thin glaze", [](Recipe& r) {
            r.note = "Clear color that darkens what is below, with a rim where it dried.";
            r.size = 90;
            r.opacity = 0.85f;
            r.smooth = 0.08f;
            r.spacing = 0.05f;
            r.tip = source_of("tip-rough-nib");
            r.angle_jitter = 1;
            r.grain = source_of("grain-cold-press");
            r.grain_scale = 0.5f;
            r.grain_depth = 0.2f;
            r.tone = Tone::Multiply;
            r.pressure_size = 0.4f;
            r.mouse_pressure = 1;
            // It takes most of the paint away again, but for the rim, and leaves clouds of it.
            Recipe water;
            water.spacing = 0.05f;
            water.hard = 0.75f;
            water.flow = 0.6f;
            water.glaze = Glaze::Light;
            water.grain = source_of("grain-clouds");
            water.grain_scale = 0.5f;
            water.grain_depth = 0.6f;
            water.pressure_size = r.pressure_size;
            r.second = std::make_shared<const Recipe>(water);
            r.second_cut = Cut::Subtract;
            r.second_size = 0.92f;
        }),
        ship("watercolor-blots", SET, "Watercolor blots", [](Recipe& r) {
            r.note = "Each click leaves a blot with a dark rim, and blots shine through each other.";
            r.size = 120;
            r.spacing = 0.7f;
            r.lateral_jitter = 0.2f;
            r.linear_jitter = 0.15f;
            r.tip = source_of("tip-bloom");
            r.angle_jitter = 1;
            r.flip_x = true;
            r.tone = Tone::Multiply;
            r.stamp_hue = 0.03f;
            r.stamp_lightness = 0.25f;
            r.size_jitter = 0.5f;
            r.pressure_size = 0.5f;
            r.mouse_pressure = 1;
        }),
        ship("old-plaster", SET, "Old plaster", [](Recipe& r) {
            r.note = "Chalky color on a rough wall, for skies, houses and backgrounds.";
            r.size = 150;
            r.flow = 0.5f;
            r.spacing = 0.08f;
            r.tip = source_of("tip-pastel");
            r.rotation = 1;
            r.angle_jitter = 0.1f;
            r.grain = source_of("grain-plaster");
            r.grain_depth = 0.6f;
            r.grain_cut = Cut::Height;
            r.stamp_hue = 0.05f;
            r.stamp_lightness = 0.2f;
            r.pressure_flow = 0.7f;
            r.mouse_pressure = 1;
        }),
    };
}

}  // namespace paint
