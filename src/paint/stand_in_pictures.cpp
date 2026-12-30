// A few simple tips and grains.
#include <algorithm>
#include <cmath>
#include <map>

#include "paint/sources.hpp"

namespace paint {

namespace {

constexpr Source TIPS[] = {{"blot", "Blot"}, {"bristles", "Bristles"}, {"ring", "Ring"}};
constexpr Source GRAINS[] = {{"weave", "Weave"}, {"specks", "Specks"}, {"stripes", "Stripes"}};
constexpr int SIDE_PX = 256;

uint8_t gray(double t) { return uint8_t(std::lround(std::clamp(t, 0.0, 1.0) * 255)); }

// `f` gets places from -1 to 1.
template <class F> Picture drawn(const char* name, F f) {
    std::vector<uint8_t> pixels;
    for (int y = 0; y < SIDE_PX; y++)
        for (int x = 0; x < SIDE_PX; x++) pixels.push_back(gray(f((x + 0.5) / SIDE_PX * 2 - 1, (y + 0.5) / SIDE_PX * 2 - 1)));
    return std::make_shared<const Gray>(SIDE_PX, SIDE_PX, std::move(pixels), name);
}

double wave(double t) { return 0.5 + 0.5 * std::sin(t * 3.14159265 * 2); }

Picture made(std::string_view key) {
    if (key == "blot") return drawn("Blot", [](double x, double y) {
        const double turn = std::atan2(y, x), rim = 0.72 + 0.12 * std::sin(turn * 5 + 1) + 0.08 * std::sin(turn * 9);
        return (rim - std::hypot(x, y)) * 24;
    });
    if (key == "bristles") return drawn("Bristles", [](double x, double y) {
        double best = 0;
        for (int i = 0; i < 11; i++) {
            const double at = -0.88 + i * 0.176, thick = 0.05 + 0.035 * wave(i * 0.37), off = 0.12 * std::sin(i * 2.3);
            best = std::max(best, (thick - std::hypot(x - at, y - off)) * 40);
        }
        return best;
    });
    if (key == "ring") return drawn("Ring", [](double x, double y) { return (0.13 - std::abs(std::hypot(x, y) - 0.8)) * 40; });
    if (key == "weave") return drawn("Weave", [](double x, double y) { return wave(x * 8) * 0.5 + wave(y * 8) * 0.5; });
    if (key == "specks") return drawn("Specks", [](double x, double y) {
        const int cx = int((x + 1) * 32), cy = int((y + 1) * 32);
        return 0.25 + 0.75 * wave(std::sin(cx * 12.9898 + cy * 78.233) * 43758.5453);
    });
    if (key == "stripes") return drawn("Stripes", [](double x, double y) { return wave((x + y) * 6); });
    return nullptr;
}

}  // namespace

std::span<const Source> tip_sources() { return TIPS; }
std::span<const Source> grain_sources() { return GRAINS; }

Picture source_of(std::string_view key) {
    static std::map<std::string, Picture, std::less<>> kept;
    if (const auto it = kept.find(key); it != kept.end()) return it->second;
    const Picture p = made(key);
    if (p) kept.emplace(key, p);
    return p;
}

}  // namespace paint
