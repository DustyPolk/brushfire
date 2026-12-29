// The loops of sections 5.5, 7.3 and 7.4 as the specification gives them, one pixel after the other. The engine does the
// same eight pixels at a time, and `loop_tests` checks that not a bit is different.
#pragma once

#include <cmath>

#include "paint/cover.hpp"
#include "paint/numbers.hpp"
#include "paint/pixels.hpp"

namespace port {

using namespace paint;


// port: coverage
inline bool cover_line(float* amount, Patch on, Spot p, Spot q, float soft, const float* grain) {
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
inline bool cover_puff(float* amount, Patch on, Spot p) {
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
inline void blend(uint32_t* to, const Pixels& before, const float* amount, Patch on, uint32_t paint, float opacity, bool keeps) {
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



// port: smear
inline void refine(float* fine, const Pixels& from, Patch on) {
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < ((on.x1 + 7) & ~7); x++) {
        int at = y * SIDE + x;
        uint32_t p = from.empty() ? 0 : from[size_t(at)];
        for (int i = 0; i < 4; i++) fine[at + i * AREA] = channel(p, i * 8);
    }
}
inline void coarsen(uint32_t* to, const float* fine, const Pixels& before, Patch on, bool keeps) {
    if (keeps && before.empty()) return;
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < ((on.x1 + 7) & ~7); x++) {
        int at = y * SIDE + x;
        float r = fine[at], g = fine[at + AREA], b = fine[at + 2 * AREA], a = fine[at + 3 * AREA];
        if (keeps) {
            float was = channel(before[size_t(at)], 24), k = was / std::max(a, 1.0e-6f);
            to[at] = whole(r * k, g * k, b * k, was);
        } else to[at] = whole(r, g, b, a);
    }
}
inline void smear(float* fine, float* carried, Patch on, int64_t cx, int64_t cy, int64_t side, Spot p, float keep, float lay) {
    const int64_t all = side * side;
    const float tight = 1.0f / (p.radius * p.radius);
    for (int y = on.y0; y < on.y1; y++) {
        float uy = float(y) + 0.5f - p.y, room = p.radius * p.radius - uy * uy;
        if (room <= 0) continue;
        float half = std::sqrt(room);
        int x = std::max(on.x0, int(std::max(std::floor(p.x - half), 0.0f)));
        int end = std::min(on.x1, int(std::max(std::ceil(p.x + half), 0.0f)));
        int64_t shift = (int64_t(y) - cy) * side - cx;
        while (x < end) {
            const bool eight = x + 8 <= end;  // the last few pixels go one by one
            const int first = x, n = eight ? 8 : 1;
            for (int k = 0; k < n; k++, x++) {
                float ux = eight ? (float(first) - p.x) + (float(k) + 0.5f) : float(x) + 0.5f - p.x;
                float near = std::max(1.0f - (ux * ux + uy * uy) * tight, 0.0f);
                float much = near * near * lay;
                int at = y * SIDE + x;
                for (int i = 0; i < 4; i++) {
                    float& c = carried[x + shift + i * all];
                    float& f = fine[at + i * AREA];
                    float old = f, paint = old + (c - old) * keep;
                    c = paint;  // what it passes mixes into what it carries
                    f = eight ? old + (paint - old) * much : old + (paint - old) * near * near * lay;
                }
            }
        }
    }
}

}  // namespace port
