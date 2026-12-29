#include "paint/cover.hpp"

#include <cmath>

#include "paint/numbers.hpp"
#include "paint/pixels.hpp"

namespace paint {

// The loops go through eight pixels at a time. The order of the terms counts: the pixels depend on it to the last bit.
// port: coverage
bool cover_line(float* amount, Patch on, Spot p, Spot q, float soft, const float* grain) {
    float dx = q.x - p.x, dy = q.y - p.y, len2 = dx * dx + dy * dy, along = len2 > 0 ? 1.0f / len2 : 0.0f, most = 0;
    for (int y = on.y0; y < on.y1; y++) {
        float uy = float(y) + 0.5f - p.y;
        for (int x8 = on.x0 & 0xf8; x8 < on.x1; x8 += 8) for (int k = 0; k < 8; k++) {
            int at = y * SIDE + x8 + k;
            float ux = (float(x8) - p.x) + (float(k) + 0.5f);
            float t = clamp((ux * dx + uy * dy) * along, 0.0f, 1.0f);
            float ex = ux - t * dx, ey = uy - t * dy, off = std::sqrt(ex * ex + ey * ey);
            float radius = p.radius + t * (q.radius - p.radius);
            float fade = std::max(radius * soft, 1.0f);
            float c = clamp((radius + 0.5f - off) / fade, 0.0f, 1.0f);
            if (soft > 0) c = c * c * (3.0f - 2.0f * c);
            c = c * (p.strength + t * (q.strength - p.strength));
            if (grain) {  // a light hand reaches only the hills of the paper
                float depth = 1.0f - grain[at];
                float g = clamp((c * 1.45f - depth) * 2.6f, 0.0f, 1.0f);
                c = g * (0.3f + 0.7f * std::min(c, 1.0f));
            }
            most = std::max(most, c);
            amount[at] = std::max(amount[at], c);
        }
    }
    return most > 0;
}
bool cover_puff(float* amount, Patch on, Spot p) {
    float tight = 1.0f / (p.radius * p.radius), most = 0;
    for (int y = on.y0; y < on.y1; y++) {
        float uy = float(y) + 0.5f - p.y;
        for (int x8 = on.x0 & 0xf8; x8 < on.x1; x8 += 8) for (int k = 0; k < 8; k++) {
            int at = y * SIDE + x8 + k;
            float ux = (float(x8) - p.x) + (float(k) + 0.5f);
            float near = std::max(1.0f - (ux * ux + uy * uy) * tight, 0.0f), c = near * near * p.strength;
            most = std::max(most, c);
            amount[at] = amount[at] + (1.0f - amount[at]) * c;
        }
    }
    return most > 0;
}
void blend(uint32_t* to, const Pixels& before, const float* amount, Patch on, uint32_t paint, float opacity, bool keeps) {
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < ((on.x1 + 7) & ~7); x++) {
        size_t at = size_t(y * SIDE + x);
        uint32_t old = before.empty() ? 0 : before[at], out = 0;
        float k = amount[at] * opacity;
        float share = (keeps ? 0.0f : 1.0f) + channel(old, 24) * (keeps ? 1.0f / 255.0f : 0.0f);
        for (int s = 0; s < 32; s += 8) {
            float c = channel(old, s);
            out |= uint32_t(c + (channel(paint, s) * share - c) * k + 0.5f) << s;
        }
        to[at] = out;
    }
}

}  // namespace paint
