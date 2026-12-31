// Brushes that come with the app and mix what they paint with what is on the canvas.
#include "paint/shipped.hpp"

namespace paint {

namespace {

// Wet paint. `charge` is how long it lasts, and `pull` how far it takes other colors along.
void wet(Recipe& r, float charge, float pull) {
    r.glaze = Glaze::UniformBlending;
    r.charge = charge;
    r.pull = pull;
}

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

Ships wet_brushes() {
    const char* const SET = "Wet";
    return {
        ship("round-oil-brush", SET, "Round oil brush", [](Recipe& r) {
            r.note = "Soft hairs full of paint that takes on the colors it goes through.";
            r.size = 56;
            r.smooth = 0.08f;
            r.spacing = 0.05f;
            r.tip = source_of("tip-bristles");
            r.rotation = 1;
            hairs(r, 6, Cut::Multiply, 0.7f);
            wet(r, 0.7f, 0.8f);
            r.pressure_size = 0.4f;
            r.pressure_bleed = 0.6f;
            r.mouse_pressure = 1;
        }),
        ship("flat-oil-brush", SET, "Flat oil brush", [](Recipe& r) {
            r.note = "Wide strokes with square ends, for walls, planes and first layers.";
            r.size = 80;
            r.smooth = 0.08f;
            r.spacing = 0.04f;
            r.tip = source_of("tip-flat-bristles");
            r.rotation = 1;
            hairs(r, 6, Cut::Multiply, 0.6f);
            wet(r, 0.65f, 0.8f);
            r.pressure_bleed = 0.7f;
            r.mouse_pressure = 1;
        }),
        ship("dry-hog-hair", SET, "Dry hog hair", [](Recipe& r) {
            r.note = "Little paint on stiff hairs. It soon runs out, and then it streaks what is there.";
            r.size = 70;
            r.smooth = 0.08f;
            r.spacing = 0.02f;
            r.tip = source_of("tip-bristles");
            r.rotation = 1;
            hairs(r, 5, Cut::Height, 0.6f);
            wet(r, 0.4f, 0.75f);
            r.pressure_bleed = 0.7f;
            r.mouse_pressure = 1;
        }),
        ship("thick-paint", SET, "Thick paint", [](Recipe& r) {
            r.note = "Heavy paint that covers at once and pushes other colors along in streaks.";
            r.size = 70;
            r.smooth = 0.08f;
            r.spacing = 0.05f;
            r.tip = source_of("tip-gouache");
            r.rotation = 1;
            hairs(r, 7, Cut::LinearHeight, 0.8f);
            wet(r, 0.9f, 0.8f);
            r.burnt_edges = 0.3f;
            r.pressure_size = 0.3f;
            r.mouse_pressure = 1;
        }),
        ship("pooling-watercolor", SET, "Pooling watercolor", [](Recipe& r) {
            r.note = "Clear color with clouds in it that gathers at the edge of the stroke.";
            r.size = 60;
            r.smooth = 0.08f;
            r.spacing = 0.05f;
            r.tip = source_of("tip-rough-nib");
            r.angle_jitter = 1;
            r.grain = source_of("grain-cold-press");
            r.grain_scale = 0.5f;
            r.grain_depth = 0.2f;
            wet(r, 1, 0.6f);
            r.burnt_edges = 0.3f;
            r.dilution = 0.2f;
            r.blur = 0.2f;
            r.pressure_size = 0.5f;
            r.mouse_pressure = 1;
            // It takes most of the paint away again, but for the rim, and leaves clouds of it.
            Recipe water;
            water.spacing = 0.05f;
            water.hard = 0.8f;
            water.flow = 0.55f;
            water.glaze = Glaze::Light;
            water.grain = source_of("grain-clouds");
            water.grain_scale = 0.65f;
            water.grain_zoom = 0.5f;
            water.grain_depth = 0.6f;
            water.pressure_size = r.pressure_size;
            r.second = std::make_shared<const Recipe>(water);
            r.second_cut = Cut::Subtract;
            r.second_size = 0.92f;
        }),
        ship("soft-wash", SET, "Soft wash", [](Recipe& r) {
            r.note = "A lot of water and little color, for skies, shadows and mist.";
            r.size = 120;
            r.smooth = 0.08f;
            r.hard = 0.3f;
            r.spacing = 0.08f;
            wet(r, 1, 0.3f);
            r.dilution = 0.65f;
            r.blur = 0.6f;
            r.wetness_jitter = 0.12f;
            r.pressure_size = 0.4f;
            r.mouse_pressure = 1;
        }),
        ship("clean-damp-brush", SET, "Clean damp brush", [](Recipe& r) {
            r.note = "Has no paint of its own and only mixes what is there.";
            r.size = 70;
            r.smooth = 0.08f;
            r.spacing = 0.05f;
            r.tip = source_of("tip-bristles");
            r.rotation = 1;
            wet(r, 0, 0.6f);
            r.pressure_bleed = 0.6f;
            r.mouse_pressure = 1;
        }),
        ship("bristle-blender", SET, "Bristle blender", [](Recipe& r) {
            r.note = "Rubs paint along in fine streaks, for hair, grass and soft edges.";
            r.does = Does::Blend;
            r.size = 70;
            r.opacity = 0.85f;
            r.smooth = 0.08f;
            r.spacing = 0.05f;
            r.tip = source_of("tip-bristles");
            r.rotation = 1;
            r.pressure_opacity = 0.3f;
            r.mouse_pressure = 1;
        }),
    };
}

}  // namespace paint
