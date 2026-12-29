#include "paint/grain.hpp"

#include <algorithm>

#include "paint/numbers.hpp"
#include "paint/sheet.hpp"

namespace paint {

// port: paper grain
static float ease(float t) { return t * t * (3.0f - 2.0f * t); }
float height(uint32_t x, uint32_t y, uint32_t seed) {
    uint32_t h = x * 0x9e3779b1u + y * 0x85ebca77u + seed * 0xc2b2ae3du;
    h = (h ^ (h >> 15)) * 0x2c1b3c6du;
    h = (h ^ (h >> 12)) * 0x297a2d39u;
    return float((h ^ (h >> 15)) >> 8) / 16777216.0f;
}
static std::vector<float> noise(uint32_t cells, uint32_t seed) {  // `cells` hills across a tile
    std::vector<float> out;
    float step = float(cells) / 256.0f;
    for (int y = 0; y < SIDE; y++) {
        float fy = float(y) * step;
        uint32_t cy = uint32_t(fy);
        float ty = ease(fy - float(cy));
        for (int x = 0; x < SIDE; x++) {
            float fx = float(x) * step;
            uint32_t cx = uint32_t(fx);
            float tx = ease(fx - float(cx));
            uint32_t right = (cx + 1) % cells, down = (cy + 1) % cells;
            float top = lerp(height(cx, cy, seed), height(right, cy, seed), tx);
            float low = lerp(height(cx, down, seed), height(right, down, seed), tx);
            out.push_back(lerp(top, low, ty));
        }
    }
    return out;
}
std::vector<float> make_grain() {
    auto fine = noise(256, 11), mid = noise(128, 23), rough = noise(32, 47);
    std::vector<float> out;
    float low = 1, high = 0;
    for (size_t i = 0; i < size_t(AREA); i++) {
        float v = fine[i] * 0.5f + mid[i] * 0.38f + rough[i] * 0.12f;
        low = std::min(low, v);
        high = std::max(high, v);
        out.push_back(v);
    }
    for (float& v : out) v = (v - low) / (high - low);
    return out;
}

const std::vector<float>& paper_grain() {
    static const std::vector<float> grain = make_grain();
    return grain;
}

}  // namespace paint
