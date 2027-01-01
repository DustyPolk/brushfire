// Brushes for grass and what else the ground is covered with.
#include "paint/shipped.hpp"

namespace paint {

namespace {

// A material that lies still on the canvas, so that strokes side by side fit together. The edge of a stroke breaks up along its shapes.
void lies_there(Recipe& r, const char* grain, float light) {
    r.size = 240;
    r.hard = 0.5f;
    r.spacing = 0.08f;
    r.glaze = Glaze::Light;
    r.grain = source_of(grain);
    r.grain_cut = Cut::Height;
    r.grain_depth = 0.55f;
    r.grain_light = light;
    r.threshold = 0.5f;
}

}  // namespace

Ships nature_brushes() {
    constexpr const char* SET = "Nature";
    return {
        ship("tall-grass", SET, "Tall grass", [](Recipe& r) {
            r.note = "Paint it from the top down, and near tufts cover those behind.";
            r.size = 250;
            r.tip = source_of("tip-tall-grass");
            r.tip_light = 0.55f;
            r.upright = true;
            r.angle_jitter = 0.03f;
            r.flip_x = true;
            r.spacing = 0.2f;
            r.lateral_jitter = 0.07f;
            r.linear_jitter = 0.1f;
            r.size_jitter = 0.4f;
            r.width_jitter = 0.2f;
            r.stamp_hue = 0.04f;
            r.stamp_lightness = 0.12f;
            r.stamp_darkness = 0.35f;
            r.stamp_second = 0.25f;
        }),
        ship("wheat-field", SET, "Wheat field", [](Recipe& r) {
            r.note = "Ripe ears on their stalks, which stand upright whichever way you go.";
            r.size = 250;
            r.tip = source_of("tip-wheat");
            r.tip_light = 0.6f;
            r.upright = true;
            r.angle_jitter = 0.03f;
            r.flip_x = true;
            r.spacing = 0.18f;
            r.lateral_jitter = 0.08f;
            r.linear_jitter = 0.1f;
            r.size_jitter = 0.35f;
            r.width_jitter = 0.2f;
            r.stamp_hue = 0.015f;
            r.stamp_lightness = 0.15f;
            r.stamp_darkness = 0.25f;
        }),
        ship("lawn", SET, "Lawn", [](Recipe& r) {
            r.note = "Short grass, seen from above.";
            lies_there(r, "grain-lawn", 0.6f);
        }),
        ship("bark", SET, "Bark", [](Recipe& r) {
            r.note = "The rough bark of an old tree, with deep furrows from top to bottom.";
            lies_there(r, "grain-bark", 0.8f);
        }),
        ship("moss", SET, "Moss", [](Recipe& r) {
            r.note = "Soft cushions of moss.";
            lies_there(r, "grain-moss", 0.7f);
        }),
        ship("fallen-leaves", SET, "Fallen leaves", [](Recipe& r) {
            r.note = "Leaves that lie on each other, no two of the same color.";
            r.size = 110;
            r.tip = source_of("tip-fallen-leaf");
            r.tip_light = 0.7f;
            r.angle_jitter = 1;
            r.flip_y = true;
            r.count = 6;
            r.spacing = 0.3f;
            r.lateral_jitter = 0.85f;
            r.linear_jitter = 0.4f;
            r.size_jitter = 0.4f;
            r.roundness_jitter = 0.35f;
            r.stamp_hue = 0.08f;
            r.stamp_lightness = 0.08f;
            r.stamp_darkness = 0.45f;
            r.stamp_second = 0.4f;
            r.most_size = 400;
        }),
        ship("dense-leaves", SET, "Dense leaves", [](Recipe& r) {
            r.note = "The leaves of a tree or a hedge, close together.";
            r.size = 56;
            r.tip = source_of("tip-fallen-leaf");
            r.tip_light = 0.7f;
            r.angle = 60;
            r.angle_jitter = 0.35f;
            r.flip_y = true;
            r.count = 16;
            r.spacing = 0.4f;
            r.lateral_jitter = 1.6f;
            r.linear_jitter = 0.8f;
            r.size_jitter = 0.4f;
            r.roundness_jitter = 0.4f;
            r.stamp_hue = 0.03f;
            r.stamp_lightness = 0.15f;
            r.stamp_darkness = 0.6f;
            r.stamp_second = 0.25f;
            r.most_size = 300;
        }),
        ship("sand-ripples", SET, "Sand ripples", [](Recipe& r) {
            r.note = "Sand that the wind has blown into ripples.";
            lies_there(r, "grain-sand", 0.6f);
        }),
        ship("soil", SET, "Soil", [](Recipe& r) {
            r.note = "Dark crumbs with small stones and roots.";
            lies_there(r, "grain-soil", 0.8f);
        }),
        ship("straw", SET, "Straw", [](Recipe& r) {
            r.note = "Dry stalks that lie across each other.";
            lies_there(r, "grain-straw", 0.7f);
        }),
    };
}

}  // namespace paint
