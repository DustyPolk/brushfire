#include "paint/cover.hpp"

#include <cmath>

#include "paint/eight.hpp"
#include "paint/pixels.hpp"

namespace paint {

// These go through eight pixels at a time. The order of the terms counts: the pixels depend on it to the last bit.

namespace {

// How far a circle goes to each side of its middle in a row that is `dy` from it, or less than 0 if not that far.
float half_width(float radius, float dy) {
    const float room = radius * radius - dy * dy;
    return room > 0 ? std::sqrt(room) : -1;
}

// Goes `v` of the way to the opacity, if that is up. Only a dab `at_full` flow can go all of it.
template <bool at_full> inline void add(float* at, F8 v, F8 opacity) {
    const F8 c = load(at), more = c + v * (opacity - c);
    if constexpr (at_full) store(at, most(c, v < 1.0f ? more : opacity));
    else store(at, most(c, more));
}

// What a part of a dab leaves where the whole one would leave `v`.
F8 part(F8 v, int halvings) {
    for (int i = 0; i < halvings; i++) v = 1.0f - root(within(1.0f - v, all(0.0f), all(1.0f)));
    return v;
}

// The mean of the tip over 4x4 places in each pixel.
F8 mean(const Tip& tip, F8 ux, float uy) {
    if (tip.square) return within(1.0f - (ux < 0.0f ? -ux : ux), all(0.0f), all(1.0f)) * std::max(1.0f - std::abs(uy), 0.0f);
    F8 sum = all(0.0f);
    for (int j = 0; j < 4; j++) {
        const float sy = uy + (float(j) * 0.25f - 0.375f);
        for (int i = 0; i < 4; i++) {
            const F8 sx = ux + (float(i) * 0.25f - 0.375f);
            sum += falloff(tip, root(sx * sx + sy * sy));
        }
    }
    return sum * (1.0f / 16.0f);
}

// The dab is a copy: the compiler has to know that nothing which is written here changes it.
template <bool at_full> bool lay(float* amount, Patch on, const Dab dab, Disc done) {
    const Tip tip = dab.tip;
    const F8 opacity = all(dab.opacity);
    const float outer = tip.tiny ? tip.extent + 0.75f : tip.extent;
    const F8 solid = part(all(dab.flow), dab.halvings);
    bool any = false;
    for (int y = on.y0; y < on.y1; y++) {
        const float uy = float(y) + 0.5f - dab.y;
        const float half = half_width(outer, uy);
        if (half < 0) continue;
        const int x0 = std::max(on.x0, int(std::max(std::floor(dab.x - half), 0.0f))) & ~7;
        const int x1 = std::min(on.x1, int(std::max(std::ceil(dab.x + half), 0.0f)));
        if (x0 >= x1) continue;
        any = true;
        // Blocks within these need no square root, or nothing at all.
        const float core = tip.tiny ? -1 : half_width(tip.core, uy);
        const float full0 = dab.x - core - 0.5f, full1 = dab.x + core - 7.5f;
        const float past = done.radius > 0 ? half_width(done.radius, float(y) + 0.5f - done.y) : -1;
        const float skip0 = done.x - past - 0.5f, skip1 = done.x + past - 7.5f;
        float* const row = amount + y * SIDE;
        for (int x = x0; x < x1; x += 8) {
            const float left = float(x);
            if (past >= 0 && left >= skip0 && left <= skip1) continue;
            if (core >= 0 && left >= full0 && left <= full1) {
                if (at_full) store(row + x, most(load(row + x), opacity));
                else add<false>(row + x, solid, opacity);
                continue;
            }
            const F8 ux = (left - dab.x) + MIDDLES;
            const F8 much = tip.tiny ? mean(tip, ux, uy) : falloff(tip, root(ux * ux + uy * uy));
            add<at_full>(row + x, part(much * dab.flow, dab.halvings), opacity);
        }
    }
    return any;
}

}  // namespace

bool lay_dab(float* amount, Patch on, const Dab& dab, Disc done) {
    return dab.flow < 1 ? lay<false>(amount, on, dab, done) : lay<true>(amount, on, dab, done);
}

void blend(uint32_t* to, const Pixels& before, const float* amount, Patch on, uint32_t paint, float opacity, bool keeps,
           Paper paper, const Noise* noise, const uint32_t* beside) {
    const float fixed = keeps ? 0.0f : 1.0f, scaled = keeps ? 1.0f / 255.0f : 0.0f;
    constexpr U8 ALONG = {0, 1, 2, 3, 4, 5, 6, 7};
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < on.x1; x += 8) {
        const int at = y * SIDE + x;
        U8 old = before.empty() ? all(0u) : load(before.data() + at), out = all(0u);
        F8 k = load(amount + at);
        if (paper.grain) {  // a light hand reaches only the hills of the paper
            const F8 depth = 1.0f - load(paper.grain + at);
            const F8 g = within((k * paper.deep * 1.45f - depth) * 2.6f, all(0.0f), all(1.0f));
            k = g * (0.3f + 0.7f * k);
        }
        k *= opacity;
        if (beside) k *= 1.0f - channel8(load(beside + at), 24) * (1.0f / 255.0f);
        F8 share = fixed + channel8(old, 24) * scaled;
        F8 round = all(0.5f);
        if (noise) {
            U8 h = (noise->x + uint32_t(x) + ALONG) * 0x9e3779b1u + (noise->y + uint32_t(y)) * 0x85ebca77u + noise->seed * 0xc2b2ae3du;
            h = (h ^ (h >> 15)) * 0x2c1b3c6du;
            h = (h ^ (h >> 12)) * 0x297a2d39u;
            // Less than half a level up or down, so an exact number stays as it is.
            round += __builtin_convertvector(I8(h >> 16), F8) * (0.98f / 65536.0f) - 0.49f;
        }
        for (int s = 0; s < 32; s += 8) {
            F8 c = channel8(old, s);
            out |= cut(c + (channel(paint, s) * share - c) * k + round) << s;
        }
        store(to + at, out);
    }
}

}  // namespace paint
