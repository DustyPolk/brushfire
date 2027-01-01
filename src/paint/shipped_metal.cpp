// Metal: plates that lie still on the canvas, and things that are laid along a stroke.
#include "paint/shipped.hpp"

namespace paint {

namespace {

// A plate that strokes uncover. Its light and shade lie still, so strokes side by side fit together without a seam.
void plate(Recipe& r, const char* picture, float light) {
    r.size = 200;
    r.spacing = 0.1f;
    r.grain = source_of(picture);
    r.grain_light = light;
    r.grain_depth = 0;
}

// A tip that drags one patch of a picture along. So the middle of the stroke is always the middle of the picture. Light in the picture of
// the tip would leave a dark line here wherever one stamp ends on the last.
void profile(Recipe& r, const char* picture, float light) {
    r.smooth = 0.4f;
    r.rotation = 1;
    r.grain = source_of(picture);
    r.grain_moves = true;
    r.grain_movement = 0;
    r.grain_offset = false;
    r.grain_rotation = 1;
    r.grain_scale = 0.5f;
    r.grain_zoom = 1;
    r.grain_light = light;
    r.grain_depth = 0;
    r.most_size = 300;
}

// The same in pieces that are as wide as the brush. After each `step` the picture comes again, and so does a piece. Each is half as long
// again as that, so that they hold together in a bend.
void pieces(Recipe& r, const char* picture, float step, float light) {
    profile(r, picture, light);
    r.tip = source_of("tip-short-piece");
    r.angle = 90;
    r.roundness = 1.5f * step;
    r.spacing = step / r.roundness;
}

// Things that lie one after the other along the stroke, with light of their own.
void things(Recipe& r, const char* picture, float spacing) {
    r.smooth = 0.4f;
    r.rotation = 1;
    r.tip = source_of(picture);
    r.tip_light = 1;
    r.spacing = spacing;
}

}  // namespace

Ships metal_brushes() {
    constexpr const char* SET = "Metal";
    return {
        ship("brushed-steel", SET, "Brushed steel", [](Recipe& r) {
            r.note = "A plate with fine hairlines from side to side.";
            plate(r, "grain-brushed-steel", 0.75f);
        }),
        ship("rusted-iron", SET, "Rusted iron", [](Recipe& r) {
            r.note = "Thick rust that blisters and flakes off, best in a rust brown.";
            plate(r, "grain-rust", 0.95f);
            r.grain_brightness = -0.12f;  // rust has no gleam, and is dark in its pits
            // A soft edge breaks up along the flakes, and the threshold makes the pieces crisp.
            r.hard = 0.7f;
            r.grain_depth = 0.4f;
            r.grain_cut = Cut::Height;
            r.threshold = 0.4f;
        }),
        ship("hammered-metal", SET, "Hammered metal", [](Recipe& r) {
            r.note = "Dents of a hammer side by side, for copper, brass or steel.";
            plate(r, "grain-hammered", 0.95f);
            r.grain_brightness = -0.06f;
        }),
        ship("tread-plate", SET, "Tread plate", [](Recipe& r) {
            r.note = "A steel floor with raised lozenges.";
            plate(r, "grain-tread-plate", 0.9f);
        }),
        ship("scratched-metal", SET, "Scratched metal", [](Recipe& r) {
            r.note = "A worn plate with scratches, dents and dull spots.";
            plate(r, "grain-scratched", 0.9f);
        }),
        ship("crumpled-foil", SET, "Crumpled foil", [](Recipe& r) {
            r.note = "Foil that was crumpled and laid flat again, for gold or silver.";
            plate(r, "grain-foil", 0.9f);
        }),
        ship("corrugated-iron", SET, "Corrugated iron", [](Recipe& r) {
            r.note = "Sheets of an old roof, with nails where they overlap.";
            plate(r, "grain-corrugated", 0.9f);
        }),
        ship("riveted-plates", SET, "Riveted plates", [](Recipe& r) {
            r.note = "Steel plates of a hull, with rivets along their sides.";
            plate(r, "grain-riveted-plates", 0.9f);
        }),
        ship("wire-fence", SET, "Wire fence", [](Recipe& r) {
            r.note = "A fence of zigzag wire that shows what is behind it.";
            plate(r, "grain-wire-fence", 0.9f);
            r.grain_depth = 1;
            r.grain_cut = Cut::HardMix;
            r.grain_contrast = 0.02f;  // so that black is no paint at all
        }),
        ship("steel-pipe", SET, "Steel pipe", [](Recipe& r) {
            r.note = "Each stroke is a pipe that shines.";
            r.size = 50;
            r.least_size = 6;
            r.tip = source_of("tip-tube");
            r.spacing = 0.025f;
            profile(r, "grain-pipe", 0.9f);
        }),
        ship("chain", SET, "Chain", [](Recipe& r) {
            r.note = "Links of a chain along the line.";
            r.size = 130;
            r.least_size = 30;
            things(r, "tip-chain", 0.732f);
            r.most_size = 400;
        }),
        ship("steel-cable", SET, "Steel cable", [](Recipe& r) {
            r.note = "A rope of twisted steel wire.";
            r.size = 34;
            r.least_size = 8;
            pieces(r, "grain-cable", 0.25f, 1);
        }),
        ship("metal-hose", SET, "Metal hose", [](Recipe& r) {
            r.note = "A hose of steel rings that bends with the line.";
            r.size = 50;
            r.least_size = 24;
            things(r, "tip-hose", 0.095f);
            r.most_size = 300;
        }),
        ship("barbed-wire", SET, "Barbed wire", [](Recipe& r) {
            r.note = "Two twisted wires with barbs.";
            r.size = 120;
            r.least_size = 40;
            things(r, "tip-barbed-wire", 0.7f);
            r.most_size = 400;
        }),
        ship("rivets", SET, "Rivets", [](Recipe& r) {
            r.note = "Rivet heads at an even distance.";
            r.size = 32;
            r.least_size = 8;
            things(r, "tip-rivet", 1.6f);
            r.rotation = 0;  // so all of them have their light on the same side
            r.most_size = 300;
        }),
    };
}

}  // namespace paint
