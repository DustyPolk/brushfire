#include "paint/smear.hpp"

#include <cmath>

#include "paint/eight.hpp"
#include "paint/pixels.hpp"

namespace paint {

void refine(float* fine, const Pixels& from, Patch on) {
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < on.x1; x += 8) {
        const int at = y * SIDE + x;
        U8 p = from.empty() ? all(0u) : load(from.data() + at);
        for (int i = 0; i < 4; i++) store(fine + at + i * AREA, channel8(p, i * 8));
    }
}

void coarsen(uint32_t* to, const float* fine, const Pixels& before, Patch on, bool keeps) {
    if (keeps && before.empty()) return;
    for (int y = on.y0; y < on.y1; y++) for (int x = on.x0 & 0xf8; x < on.x1; x += 8) {
        const int at = y * SIDE + x;
        F8 r = load(fine + at), g = load(fine + at + AREA), b = load(fine + at + 2 * AREA), a = load(fine + at + 3 * AREA);
        if (keeps) {
            F8 was = channel8(load(before.data() + at), 24), k = was / most(a, all(1.0e-6f));
            store(to + at, whole8(r * k, g * k, b * k, was));
        } else store(to + at, whole8(r, g, b, a));
    }
}

void smear(float* fine, float* carried, Patch on, int64_t cx, int64_t cy, int64_t side, Spot p, float keep, float lay) {
    const int64_t plane = side * side;
    const float tight = 1.0f / (p.radius * p.radius);
    for (int y = on.y0; y < on.y1; y++) {
        const float uy = float(y) + 0.5f - p.y, room = p.radius * p.radius - uy * uy;
        if (room <= 0) continue;
        const float half = std::sqrt(room);
        int x = std::max(on.x0, int(std::max(std::floor(p.x - half), 0.0f)));
        const int end = std::min(on.x1, int(std::max(std::ceil(p.x + half), 0.0f)));
        // What it passes mixes into what it carries, and some of that stays there.
        float* const row = fine + y * SIDE;
        float* const load_row = carried + (int64_t(y) - cy) * side - cx;
        for (; x + 8 <= end; x += 8) {
            F8 ux = (float(x) - p.x) + MIDDLES;
            F8 near = most(1.0f - (ux * ux + uy * uy) * tight, all(0.0f)), much = near * near * lay;
            for (int i = 0; i < 4; i++) {
                float* c = load_row + x + i * plane;
                float* f = row + x + i * AREA;
                F8 old = load(f), paint = old + (load(c) - old) * keep;
                store(c, paint);
                store(f, old + (paint - old) * much);
            }
        }
        // The last few pixels go one by one, with the terms in another order.
        for (; x < end; x++) {
            float ux = float(x) + 0.5f - p.x;
            float near = std::max(1.0f - (ux * ux + uy * uy) * tight, 0.0f);
            for (int i = 0; i < 4; i++) {
                float& c = load_row[x + i * plane];
                float& f = row[x + i * AREA];
                float old = f, paint = old + (c - old) * keep;
                c = paint;
                f = old + (paint - old) * near * near * lay;
            }
        }
    }
}

}  // namespace paint
