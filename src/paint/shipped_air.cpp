// Airbrushes and sprays that come with the app.
#include "paint/shipped.hpp"

namespace paint {

Ships air_brushes() {
    const char* const SET = "Airbrushes";
    return {
        ship("soft-shading", SET, "Soft shading", [](Recipe& r) {
            r.note = "Shades or lights up the color below and keeps it alive, but pure white stays white.";
            r.size = 220;
            r.hard = 0;
            r.flow = 0.12f;
            r.spacing = 0.06f;
            r.sprays = true;
            r.tone = Tone::SoftLight;
            r.pressure_flow = 1;
            r.mouse_pressure = 1;
        }),
        ship("firm-airbrush", SET, "Firm airbrush", [](Recipe& r) {
            r.note = "A clear edge that is still soft, for round forms.";
            r.size = 80;
            r.hard = 0.7f;
            r.flow = 0.3f;
            r.spacing = 0.06f;
            r.sprays = true;
            r.pressure_size = 0.4f;
            r.pressure_flow = 0.8f;
            r.mouse_pressure = 1;
        }),
        ship("soft-line", SET, "Soft line", [](Recipe& r) {
            r.note = "A thin line without edges that ends in a point, for hair and gleams.";
            r.size = 26;
            r.smooth = 0.25f;
            r.hard = 0;
            r.spacing = 0.05f;
            r.taper_start = 1;
            r.taper_end = 8;
            r.taper_tip = 0;
            r.glaze = Glaze::Light;
            r.pressure_size = 0.4f;
            r.mouse_pressure = 1;
            r.most_size = 200;
        }),
        ship("stencil-shade", SET, "Stencil shade", [](Recipe& r) {
            r.note = "Crisp left of the stroke and fading to its right, for folds and ribbons.";
            r.size = 160;
            r.smooth = 0.15f;
            r.spacing = 0.014f;
            r.tip = source_of("tip-stencil");
            r.rotation = 1;
            r.glaze = Glaze::Light;
            r.pressure_opacity = 0.5f;
            r.mouse_pressure = 1;
        }),
        ship("grainy-shade", SET, "Grainy shade", [](Recipe& r) {
            r.note = "Fades out in grains instead of gray, like an old print.";
            r.size = 180;
            r.hard = 0;
            r.flow = 0.2f;
            r.spacing = 0.08f;
            r.sprays = true;
            r.grain = source_of("grain-fine-noise");
            r.grain_scale = 0.5f;
            r.grain_cut = Cut::HardMix;
            r.pressure_flow = 1;
            r.mouse_pressure = 1;
        }),
        ship("spray-can", SET, "Spray can", [](Recipe& r) {
            r.note = "Drops that get denser where the hand rests, as from a can.";
            r.size = 140;
            r.spacing = 0.08f;
            r.lateral_jitter = 0.05f;
            r.linear_jitter = 0.05f;
            r.sprays = true;
            r.tip = source_of("tip-coarse-spray");
            r.angle_jitter = 1;
            r.pressure_size = 0.35f;
            r.mouse_pressure = 1;
        }),
        ship("fine-mist", SET, "Fine mist", [](Recipe& r) {
            r.note = "A cloud of tiny drops, for fog, dust and a little life on flat color.";
            r.size = 240;
            r.flow = 0.6f;
            r.spacing = 0.12f;
            r.lateral_jitter = 0.15f;
            r.linear_jitter = 0.15f;
            r.sprays = true;
            r.tip = source_of("tip-fine-spray");
            r.angle_jitter = 1;
            r.size_jitter = 0.3f;
            r.pressure_flow = 0.8f;
            r.mouse_pressure = 1;
        }),
        ship("thrown-paint", SET, "Thrown paint", [](Recipe& r) {
            r.note = "Drops and splashes, one for each click, and more along a stroke.";
            r.size = 180;
            r.spacing = 0.5f;
            r.lateral_jitter = 0.3f;
            r.linear_jitter = 0.3f;
            r.tip = source_of("tip-splatter");
            r.angle_jitter = 1;
            r.count = 2;
            r.flip_x = true;
            r.roundness_jitter = 0.4f;
            r.size_jitter = 0.7f;
            r.pressure_size = 0.5f;
            r.mouse_pressure = 1;
        }),
    };
}

}  // namespace paint
