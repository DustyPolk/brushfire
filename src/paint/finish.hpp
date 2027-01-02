// What becomes of all that a stroke covers before it goes onto the layer: its rim, the second brush, the grain, and how its
// paint goes together with what is there.
#pragma once

#include "paint/stamp.hpp"

namespace paint {

struct Finish {
    uint32_t paint = 0;           // 0 rubs out. Not used if the stamps have colors of their own
    float opacity = 1;
    bool keeps = false;           // the layer is locked, so its alpha stays
    Tone tone = Tone::Normal;
    bool mixes = false;           // wet paint: the colors of the stroke are what the canvas becomes, and where they are thin it gets thin
    // The rim. How wide it is goes with how strong it is, see docs/brush-suite.md.
    float wet = 0, burnt = 0;
    Tone burnt_tone = Tone::Multiply;
    Cut second = Cut::Multiply;   // what the second brush does to the first one
    Paper paper;                  // see `blend`
    const Copies* grain = nullptr;  // only one that lies still on the canvas
    Cut cut = Cut::Multiply;
    float depth = 1, grain_gain = 1, grain_lift = 0;
    float light = 0;              // how much lighter and darker the grain makes the paint, see `shade_of`
    Turned lies;                  // from the canvas to pixels of the grain, those of the first of its copies
    double grain_x = 0, grain_y = 0;  // the pixel of the grain at the corner of the tile
    // What is covered less than the level is cut away, 0 for none. The edge is as steep as that, and at least so steep that bare
    // places stay bare and full ones stay full.
    float level = 0, sharp = 1;
    const Noise* noise = nullptr; // see `blend`
};

// Paints some blocks of a tile. `before` is empty if there was no tile, and `second` is null if there is no second brush. The
// alpha of `beside` holds paint off, all of it at 255.
void finish(uint32_t* to, const Pixels& before, const Planes& planes, const float* second, const Blocks& on, const Finish& how,
            const uint32_t* beside = nullptr);

}  // namespace paint
