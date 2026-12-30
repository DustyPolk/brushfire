// A plain stand-in for how a tile is painted, one pixel after the other, until the fast one is there.
#include "paint/finish.hpp"

#include <algorithm>
#include <cmath>

#include "paint/numbers.hpp"
#include "paint/pixels.hpp"

namespace paint {

float cut_by(Cut cut, float a, float m, float depth);
float grain_at(const Copies& grain, const Turned& lies, float u, float v, float gain, float lift);

namespace {

float step_up(float to, float x) {
    const float t = clamp(to > 0 ? x / to : 1.0f, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// What becomes of a channel `s` over `b`, both from 0 to 1. The few that go by all channels at once are like Normal here.
float toned(Tone tone, float b, float s) {
    switch (tone) {
        case Tone::Multiply: return b * s;
        case Tone::Darken: return std::min(b, s);
        case Tone::ColorBurn: return b >= 1 ? 1 : s <= 0 ? 0 : 1 - std::min((1 - b) / s, 1.0f);
        case Tone::LinearBurn: return std::max(b + s - 1, 0.0f);
        case Tone::Lighten: return std::max(b, s);
        case Tone::Screen: return b + s - b * s;
        case Tone::ColorDodge: return b <= 0 ? 0 : s >= 1 ? 1 : std::min(b / (1 - s), 1.0f);
        case Tone::Add: return std::min(b + s, 1.0f);
        case Tone::Overlay: return b < 0.5f ? 2 * b * s : 1 - 2 * (1 - b) * (1 - s);
        case Tone::HardLight: return s < 0.5f ? 2 * b * s : 1 - 2 * (1 - b) * (1 - s);
        case Tone::LinearLight: return clamp(b + 2 * s - 1, 0.0f, 1.0f);
        case Tone::PinLight: return s < 0.5f ? std::min(b, 2 * s) : std::max(b, 2 * s - 1);
        case Tone::HardMix: return b + s >= 1 ? 1 : 0;
        case Tone::Difference: return std::abs(b - s);
        case Tone::Exclusion: return b + s - 2 * b * s;
        case Tone::Subtract: return std::max(b - s, 0.0f);
        case Tone::Divide: return s <= 0 ? 1 : std::min(b / s, 1.0f);
        default: return s;
    }
}

}  // namespace

void finish(uint32_t* to, const Pixels& before, const Planes& planes, const float* second, Patch on, const Finish& how, const uint32_t* beside) {
    const bool rubs = how.paint == 0 && !planes.color;
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0; x < on.x1; x++) {
        const int at = y * SIDE + x;
        const uint32_t old = before.empty() ? 0 : before[size_t(at)];
        float c = planes.amount[at], ink[3];
        const float rim = planes.rim ? planes.rim[at] : 1;
        if (how.wet > 0) c *= step_up(0.6f * how.wet, rim);
        if (second) c = cut_by(how.second, c, second[at], 1);
        if (how.grain) {
            const float dx = float(x) + 0.5f, dy = float(y) + 0.5f;
            const float u = float(how.grain_x) + how.lies.xx * dx + how.lies.xy * dy, v = float(how.grain_y) + how.lies.yx * dx + how.lies.yy * dy;
            c = cut_by(how.cut, c, grain_at(*how.grain, how.lies, u, v, how.grain_gain, how.grain_lift), how.depth);
        }
        if (how.paper.grain) {
            const float g = clamp((c * how.paper.deep * 1.45f - (1 - how.paper.grain[at])) * 2.6f, 0.0f, 1.0f);
            c = g * (0.3f + 0.7f * c);
        }
        if (how.level > 0) {
            const float level = std::min(how.level, 0.998f), sharp = std::max({how.sharp, 0.5f / level, 0.5f / (1 - level)});
            c = clamp((c - level) * sharp + 0.5f, 0.0f, 1.0f);
        }
        c *= how.opacity;
        if (beside) c *= 1 - channel(beside[at], 24) / 255;
        for (int i = 0; i < 3; i++) {
            ink[i] = channel(how.paint, i * 8);
            if (planes.color) ink[i] = planes.color[at + 3 * AREA] > 0 ? planes.color[at + i * AREA] / planes.color[at + 3 * AREA] : 0;
            if (how.burnt > 0) ink[i] += (toned(how.burnt_tone, ink[i] / 255, ink[i] / 255) * 255 - ink[i]) * how.burnt * (1 - step_up(0.1f + 0.4f * how.burnt, rim));
        }
        const float a = channel(old, 24) / 255, share = rubs ? 0 : how.keeps ? a : 1;
        float round = 0.5f;
        if (how.noise) {
            uint32_t h = (how.noise->x + uint32_t(x)) * 0x9e3779b1u + (how.noise->y + uint32_t(y)) * 0x85ebca77u + how.noise->seed * 0xc2b2ae3du;
            h = (h ^ (h >> 15)) * 0x2c1b3c6du;
            h = (h ^ (h >> 12)) * 0x297a2d39u;
            round += float(h >> 16) * (0.98f / 65536.0f) - 0.49f;
        }
        uint32_t out = 0;
        for (int i = 0; i < 4; i++) {
            const float was = channel(old, i * 8);
            float now = i == 3 ? 255 : ink[i];
            if (i < 3 && how.tone != Tone::Normal && a > 0) now += (toned(how.tone, std::min(was / 255 / a, 1.0f), now / 255) * 255 - now) * a;
            out |= uint32_t(clamp(was + (now * share - was) * c + round, 0.0f, 255.0f)) << (i * 8);
        }
        to[at] = out;
    }
}

}  // namespace paint
