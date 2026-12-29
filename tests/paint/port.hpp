// The loops that lay paint on tiles, one pixel after the other. The engine does the
// same eight pixels at a time, and `loop_tests` checks that not a bit is different.
#pragma once

#include <cmath>

#include "paint/cover.hpp"
#include "paint/numbers.hpp"
#include "paint/pixels.hpp"
#include "paint/smear.hpp"

namespace port {

using namespace paint;


// port: coverage
inline bool lay_dab(float* amount, Patch on, const Dab& dab, Disc done) {
    const Tip& tip = dab.tip;
    const float outer = tip.tiny ? tip.extent + 0.75f : tip.extent;
    bool any = false;
    for (int y = on.y0; y < on.y1; y++) {
        const float uy = float(y) + 0.5f - dab.y, room = outer * outer - uy * uy;
        if (room <= 0) continue;
        const float half = std::sqrt(room);
        const int x0 = std::max(on.x0, int(std::max(std::floor(dab.x - half), 0.0f))) & ~7;
        const int x1 = std::min(on.x1, int(std::max(std::ceil(dab.x + half), 0.0f)));
        const float vy = float(y) + 0.5f - done.y, left = done.radius * done.radius - vy * vy;
        for (int x8 = x0; x8 < x1; x8 += 8) {
            any = true;
            // A block is left alone only as a whole.
            if (done.radius > 0 && left > 0 && float(x8) >= done.x - std::sqrt(left) - 0.5f && float(x8) <= done.x + std::sqrt(left) - 7.5f)
                continue;
            for (int k = 0; k < 8; k++) {
                const float ux = (float(x8) - dab.x) + (float(k) + 0.5f);
                float much = 0;
                if (tip.square) much = clamp(1.0f - std::abs(ux), 0.0f, 1.0f) * std::max(1.0f - std::abs(uy), 0.0f);
                else if (!tip.tiny) much = falloff(tip, std::sqrt(ux * ux + uy * uy));
                else {
                    for (int j = 0; j < 4; j++) {
                        const float sy = uy + (float(j) * 0.25f - 0.375f);
                        for (int i = 0; i < 4; i++) {
                            const float sx = ux + (float(i) * 0.25f - 0.375f);
                            much += falloff(tip, std::sqrt(sx * sx + sy * sy));
                        }
                    }
                    much *= 1.0f / 16.0f;
                }
                float& c = amount[y * SIDE + x8 + k];
                float v = much * dab.flow;
                for (int i = 0; i < dab.halvings; i++) v = 1.0f - std::sqrt(clamp(1.0f - v, 0.0f, 1.0f));
                if (c < dab.opacity) c = v < 1.0f ? c + v * (dab.opacity - c) : dab.opacity;
            }
        }
    }
    return any;
}
inline void blend(uint32_t* to, const Pixels& before, const float* amount, Patch on, uint32_t paint, float opacity, bool keeps,
                  Paper paper, const Noise* noise) {
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < ((on.x1 + 7) & ~7); x++) {
        size_t at = size_t(y * SIDE + x);
        uint32_t old = before.empty() ? 0 : before[at], out = 0;
        float k = amount[at];
        if (paper.grain) {
            float depth = 1.0f - paper.grain[at];
            float g = clamp((k * paper.deep * 1.45f - depth) * 2.6f, 0.0f, 1.0f);
            k = g * (0.3f + 0.7f * k);
        }
        k *= opacity;
        float share = (keeps ? 0.0f : 1.0f) + channel(old, 24) * (keeps ? 1.0f / 255.0f : 0.0f);
        float round = 0.5f;
        if (noise) {
            uint32_t h = (noise->x + uint32_t(x)) * 0x9e3779b1u + (noise->y + uint32_t(y)) * 0x85ebca77u + noise->seed * 0xc2b2ae3du;
            h = (h ^ (h >> 15)) * 0x2c1b3c6du;
            h = (h ^ (h >> 12)) * 0x297a2d39u;
            round += float(h >> 16) * (0.98f / 65536.0f) - 0.49f;
        }
        for (int s = 0; s < 32; s += 8) {
            float c = channel(old, s);
            out |= uint32_t(c + (channel(paint, s) * share - c) * k + round) << s;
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
inline void smear(float* fine, Finger& finger, Patch on, int64_t cx, int64_t cy, float strength, bool first) {
    const int64_t side = finger.side, plane = side * side;
    for (int y = on.y0; y < on.y1; y++) {
        const int64_t j = y - cy;
        if (j < 0 || j >= side) continue;
        for (int x = on.x0; x < on.x1; x++) {
            const int64_t i = x - cx;
            if (i < finger.from[size_t(j)] || i >= finger.to[size_t(j)]) continue;
            for (int k = 0; k < 4; k++) {
                float& c = finger.carried[size_t(k * plane + j * side + i)];
                float& f = fine[k * AREA + y * SIDE + x];
                const float was = f;
                if (first) c = was;
                else {
                    f = was + (c - was) * (finger.tip[size_t(j * side + i)] * strength);
                    c = c * strength + was * (1.0f - strength);
                }
            }
        }
    }
}

}  // namespace port
