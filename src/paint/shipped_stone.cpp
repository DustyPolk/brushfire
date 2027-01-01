// Brushes that paint stone. Their grains lie still on the canvas, so strokes side by side fit together, and they are light and shade on
// the color. At the edge of a stroke the deep places end first, so it breaks off along the shapes of the stone.
#include "paint/shipped.hpp"

namespace paint {

namespace {

// `depth` is how far the edge of a stroke is broken up.
void lies_still(Recipe& r, const char* grain, float light, float hard, float depth) {
    r.hard = hard;
    r.spacing = 0.08f;
    r.grain = source_of(grain);
    r.grain_light = light;
    r.grain_cut = Cut::Height;
    r.grain_depth = depth;
    r.threshold = 0.5f;
}

}  // namespace

Ships stone_brushes() {
    constexpr const char* SET = "Stone";
    return {
        ship("shale", SET, "Shale", [](Recipe& r) {
            r.note = "Thin layers of stone that are broken off one above the other.";
            r.size = 240;
            lies_still(r, "grain-shale", 0.9f, 0.6f, 0.5f);
        }),
        ship("cliff-face", SET, "Cliff face", [](Recipe& r) {
            r.note = "Rough rock with big flat sides and sharp edges.";
            r.size = 260;
            lies_still(r, "grain-cliff", 0.85f, 0.6f, 0.5f);
        }),
        ship("loose-rocks", SET, "Loose rocks", [](Recipe& r) {
            r.note = "A bank of boulders, which is best painted from the top down.";
            r.size = 110;
            r.tip = source_of("tip-boulder");
            r.tip_light = 1;
            // None is mirrored, as the light and the shadows on the ground would then come from both sides.
            r.count = 5;
            r.spacing = 0.2f;
            r.lateral_jitter = 0.65f;
            r.linear_jitter = 0.3f;
            r.size_jitter = 0.6f;
            r.angle_jitter = 0.16f;
            r.roundness_jitter = 0.3f;
            r.stamp_lightness = 0.12f;
            r.stamp_darkness = 0.22f;
            r.stamp_saturation = 0.1f;
            r.most_size = 400;
        }),
        ship("pebbles", SET, "Pebbles", [](Recipe& r) {
            r.note = "Round stones of all sizes, as on a beach.";
            r.size = 240;
            lies_still(r, "grain-gravel", 0.9f, 0.6f, 0.6f);
        }),
        ship("polished-granite", SET, "Polished granite", [](Recipe& r) {
            r.note = "Light, gray and black crystals that have grown into each other.";
            r.size = 220;
            lies_still(r, "grain-granite", 0.8f, 0.9f, 0.3f);
        }),
        ship("marble", SET, "Marble", [](Recipe& r) {
            r.note = "Soft clouds with thin veins that branch and fade.";
            r.size = 240;
            lies_still(r, "grain-marble", 0.65f, 0.9f, 0.2f);
        }),
        ship("cracked-earth", SET, "Cracked earth", [](Recipe& r) {
            r.note = "Dry mud in plates, with deep cracks between them.";
            r.size = 260;
            lies_still(r, "grain-cracked-earth", 0.85f, 0.6f, 0.55f);
        }),
        ship("stone-wall", SET, "Stone wall", [](Recipe& r) {
            r.note = "A wall of rough stones that were laid without mortar.";
            r.size = 260;
            lies_still(r, "grain-stone-wall", 0.9f, 0.6f, 0.55f);
        }),
    };
}

}  // namespace paint
