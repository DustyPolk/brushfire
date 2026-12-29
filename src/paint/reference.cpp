#include "paint/reference.hpp"

#include <algorithm>
#include <cmath>

namespace paint {

uint32_t Reference::pixel_at(double x, double y) const {
    if (!shows() || w == 0 || h == 0) return 0;
    const Point local = rotate(minus({x, y}, pose.mid), -pose.turn);
    if (std::abs(local.x) > pose.w || std::abs(local.y) > pose.h) return 0;
    const double u = (local.x + pose.w) / (2 * pose.w), v = (local.y + pose.h) / (2 * pose.h);
    const size_t px = std::min(size_t(std::floor(u * w)), size_t(w) - 1), py = std::min(size_t(std::floor(v * h)), size_t(h) - 1);
    const size_t at = (py * w + px) * 4;
    if (at + 3 >= pixels.size()) return 0;
    const uint32_t alpha = uint32_t(std::round(float(pixels[at + 3]) * opacity));
    uint32_t out = alpha << 24;
    for (size_t i = 0; i < 3; i++) out |= (pixels[at + i] * alpha + 127) / 255 << (i * 8);
    return out;
}

}  // namespace paint
