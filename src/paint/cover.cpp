#include "paint/cover.hpp"

#include "paint/eight.hpp"
#include "paint/pixels.hpp"

namespace paint {

// These go through eight pixels at a time. The order of the terms counts: the pixels depend on it to the last bit.

bool cover_line(float* amount, Patch on, Spot p, Spot q, float soft, const float* grain) {
    const float dx = q.x - p.x, dy = q.y - p.y, len2 = dx * dx + dy * dy, along = len2 > 0 ? 1.0f / len2 : 0.0f;
    const F8 zero = all(0.0f), one = all(1.0f);
    F8 top = zero;
    for (int y = on.y0; y < on.y1; y++) {
        const float uy = float(y) + 0.5f - p.y;
        for (int x = on.x0 & 0xf8; x < on.x1; x += 8) {
            float* at = amount + y * SIDE + x;
            F8 ux = (float(x) - p.x) + MIDDLES;
            F8 t = within((ux * dx + uy * dy) * along, zero, one);
            F8 ex = ux - t * dx, ey = uy - t * dy, off = root(ex * ex + ey * ey);
            F8 radius = p.radius + t * (q.radius - p.radius);
            F8 fade = most(radius * soft, one);
            F8 c = within((radius + 0.5f - off) / fade, zero, one);
            if (soft > 0) c = c * c * (3.0f - 2.0f * c);
            c = c * (p.strength + t * (q.strength - p.strength));
            if (grain) {  // a light hand reaches only the hills of the paper
                F8 depth = 1.0f - load(grain + y * SIDE + x);
                F8 g = within((c * 1.45f - depth) * 2.6f, zero, one);
                c = g * (0.3f + 0.7f * least(c, one));
            }
            top = most(top, c);
            store(at, most(load(at), c));
        }
    }
    return any_above(top, 0);
}

bool cover_puff(float* amount, Patch on, Spot p) {
    const float tight = 1.0f / (p.radius * p.radius);
    F8 top = all(0.0f);
    for (int y = on.y0; y < on.y1; y++) {
        const float uy = float(y) + 0.5f - p.y;
        for (int x = on.x0 & 0xf8; x < on.x1; x += 8) {
            float* at = amount + y * SIDE + x;
            F8 ux = (float(x) - p.x) + MIDDLES;
            F8 near = most(1.0f - (ux * ux + uy * uy) * tight, all(0.0f)), c = near * near * p.strength;
            top = most(top, c);
            F8 old = load(at);
            store(at, old + (1.0f - old) * c);
        }
    }
    return any_above(top, 0);
}

void blend(uint32_t* to, const Pixels& before, const float* amount, Patch on, uint32_t paint, float opacity, bool keeps) {
    const float fixed = keeps ? 0.0f : 1.0f, scaled = keeps ? 1.0f / 255.0f : 0.0f;
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < on.x1; x += 8) {
        const int at = y * SIDE + x;
        U8 old = before.empty() ? all(0u) : load(before.data() + at), out = all(0u);
        F8 k = load(amount + at) * opacity;
        F8 share = fixed + channel8(old, 24) * scaled;
        for (int s = 0; s < 32; s += 8) {
            F8 c = channel8(old, s);
            out |= cut(c + (channel(paint, s) * share - c) * k + 0.5f) << s;
        }
        store(to + at, out);
    }
}

}  // namespace paint
