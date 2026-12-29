// One pixel: premultiplied sRGB, 0xAABBGGRR. All blending is done on these values as they are.
#pragma once

#include <algorithm>
#include <cstdint>

namespace paint {

// port: paper
inline uint32_t on_paper(uint32_t p) {  // over white, opaque
    uint32_t left = 255 - (p >> 24);
    return 0xff000000u | ((p & 0x00ffffffu) + left * 0x00010101u);
}
inline uint32_t straight(uint32_t p) {  // premultiplied to straight alpha
    uint32_t a = p >> 24;
    if (a == 0 || a == 255) return p;
    uint32_t out = a << 24;
    for (int s : {0, 8, 16}) out |= std::min((((p >> s) & 255) * 255 + a / 2) / a, 255u) << s;
    return out;
}

// How far apart two pixels are in the channel that differs most.
inline uint32_t apart(uint32_t a, uint32_t b) {
    uint32_t most = 0;
    for (int s : {0, 8, 16, 24}) {
        const uint32_t x = (a >> s) & 255, y = (b >> s) & 255;
        most = std::max(most, x > y ? x - y : y - x);
    }
    return most;
}

inline float channel(uint32_t p, int shift) { return float((p >> shift) & 255); }
inline uint32_t whole(float r, float g, float b, float a) {
    return uint32_t(r + 0.5f) | uint32_t(g + 0.5f) << 8 | uint32_t(b + 0.5f) << 16 | uint32_t(a + 0.5f) << 24;
}

// A pixel of a layer over the ones below it. `opacity` weakens the top one, alpha and all.
// port: over
inline uint32_t over(uint32_t low, uint32_t top, float opacity, bool multiply) {
    const float part = 1.0f / 255.0f;
    float t[4], l[4], o[4];
    for (int i = 0; i < 4; i++) {
        t[i] = channel(top, i * 8) * opacity;
        l[i] = channel(low, i * 8);
    }
    float left = 1.0f - t[3] * part, bare = 1.0f - l[3] * part;
    for (int i = 0; i < 3; i++)
        o[i] = multiply ? t[i] * bare + l[i] * left + t[i] * l[i] * part : t[i] + l[i] * left;
    o[3] = t[3] + l[3] * left;
    return whole(o[0], o[1], o[2], o[3]);
}
// The same, but only as far as there is something below, which stays as see-through as it was.
inline uint32_t atop(uint32_t low, uint32_t top, float opacity, bool multiply) {
    const float part = 1.0f / 255.0f;
    float t[4], l[4], o[3];
    for (int i = 0; i < 4; i++) {
        t[i] = channel(top, i * 8) * opacity;
        l[i] = channel(low, i * 8);
    }
    const float left = 1.0f - t[3] * part;
    for (int i = 0; i < 3; i++) o[i] = t[i] * (multiply ? l[i] : l[3]) * part + l[i] * left;
    return whole(o[0], o[1], o[2], l[3]);
}

}  // namespace paint
