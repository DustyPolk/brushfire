// The round tip of a brush: a solid core, and around it a shoulder that falls off as exp(-u), with
// u = ((d - core) / shoulder)² (docs/brushes.md).
#pragma once

namespace paint {

struct Tip {
    float core = 0;      // places from the middle that it covers fully
    float shoulder = 0;  // how far outside of that 1/e of the strength is left
    float sharp = 0;     // 1 / shoulder
    float extent = 0;    // where it ends
    float half = 0;      // where it is half as strong as in the middle
    bool tiny = false;   // so small that a pixel gets the mean of 4x4 places in it
};
Tip tip_of(float radius, float hard);

// How strong the tip is at some distance from its middle, 0 to 1. For one float or eight. No exp, so that every
// compiler gives the same bits: (1 - u/64)^64 is six squarings.
template <class F> inline F falloff(const Tip& t, F d) {
    F x = d > t.core ? (d - t.core) * t.sharp : F{};
    F g = 1.0f - x * x * (1.0f / 64.0f);
    g = g > 0.0f ? g : F{};
    g *= g;
    g *= g;
    g *= g;
    g *= g;
    g *= g;
    g *= g;
    return d < t.extent ? g : F{};
}

}  // namespace paint
