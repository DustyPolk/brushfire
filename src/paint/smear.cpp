#include "paint/smear.hpp"

#include <cmath>

#include "paint/numbers.hpp"
#include "paint/pixels.hpp"

namespace paint {

// port: smear
void refine(float* fine, const Pixels& from, Patch on) {
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < ((on.x1 + 7) & ~7); x++) {
        int at = y * SIDE + x;
        uint32_t p = from.empty() ? 0 : from[size_t(at)];
        for (int i = 0; i < 4; i++) fine[at + i * AREA] = channel(p, i * 8);
    }
}
void coarsen(uint32_t* to, const float* fine, const Pixels& before, Patch on, bool keeps) {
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
void smear(float* fine, float* carried, Patch on, int64_t cx, int64_t cy, int64_t side, Spot p, float keep, float lay) {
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

}  // namespace paint
