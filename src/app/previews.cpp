#include "app/previews.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <numbers>

#include "paint/brush.hpp"
#include "paint/crew.hpp"
#include "paint/drawing.hpp"

namespace app {

using namespace paint;

namespace {

constexpr auto SPEND = std::chrono::milliseconds(4);  // on one picture of the window
constexpr size_t AT_ONCE = 4;                         // strokes, so that the cores can share them
constexpr size_t MOST = 32'000'000;                   // bytes to keep. Past that, the strokes that are out of sight go
constexpr uint32_t LIGHT = 0xececec, BLUE = 0xe09f3f;  // the way the engine writes them. The first one is that of the text
constexpr uint32_t GRAY = 0xa0a0a0;                   // leaves room for lighter and for darker paint

// Another number for every recipe that paints in another way, whatever they are called. It does not look into the pictures, as those
// of the app are only made when somebody does.
uint64_t print_of(const Recipe& r) {
    uint64_t h = 0xcbf29ce484222325u;
    auto mix = [&](uint64_t v) {
        h = (h ^ v) * 0x9e3779b97f4a7c15u;
        h ^= h >> 32;
    };
    for (const Setting& s : settings()) mix(std::bit_cast<uint32_t>(s.get(r)));
    for (const Picture* p : {&r.tip, &r.grain}) mix(std::bit_cast<uintptr_t>(p->get()));
    for (const Bend::Knot& k : r.pressure.knots()) mix(uint64_t(std::bit_cast<uint32_t>(k.x)) << 32 | std::bit_cast<uint32_t>(k.y));
    mix(r.second ? print_of(*r.second) : 0);
    return h;
}

int pixels_of(double units, double scale) { return int(std::lround(units * scale)); }

uint64_t key_of(const Previews::Want& want) {
    const uint64_t size = uint64_t(uint32_t(pixels_of(want.w, want.scale))) << 32 | uint32_t(pixels_of(want.h, want.scale));
    return print_of(*want.make) ^ size * 0x9e3779b97f4a7c15u;
}

// A row to paint on, with its corner at the origin.
struct Row {
    double w, h, scale;
    double side = 0.44 * h, wide = w - 2 * side;  // what is left free at the ends, and how far the stroke goes
    Drawing drawing{};

    // Paints a flat S over the whole width, or only over a part of it, pressing harder in its middle.
    void sweep(const Brush& brush, uint32_t color, double rise, double from = 0, double to = 1) {
        constexpr int STEPS = 36;
        constexpr double PACE = 0.6;  // units in a millisecond, which is a hand that does not hurry
        for (int i = 0; i <= STEPS; i++) {
            const double t = from + (to - from) * i / STEPS;
            const Touch touch{.x = (side + t * wide) * scale, .y = (h / 2 - std::sin((t - 0.5) * 2 * std::numbers::pi) * rise * h) * scale,
                              .pressure = float(0.25 + 0.75 * std::sin(t * std::numbers::pi)),
                              .at_ns = 1'000'000'000 + uint64_t((t - from) * wide / PACE * 1e6)};
            if (i == 0) drawing.press(brush, color, 1 / scale, touch);
            else drawing.follow(touch);
        }
        drawing.lift();
    }
    // The same with a round brush, for something that is to be under the stroke.
    void prepare(double size, float opacity, uint32_t color, double rise, double from = 0, double to = 1) {
        static const Make plain = std::make_shared<const Recipe>();
        sweep({.make = plain, .size = float(size * scale), .opacity = opacity}, color, rise, from, to);
    }
};

Preview stroke_of(const Previews::Want& want) {
    Recipe r = *want.make;
    // What takes the shaking out of a hand would only make the stroke shorter.
    r.pressure_smoothing = r.stabilization = r.motion_filtering = 0;
    r.least_size = 1, r.most_size = 500;
    // The stamps of a brush that blends take long, and a few on each place say as much as many.
    if (r.does == Does::Blend) r.count = std::min(r.count, 4);
    Row row{want.w, want.h, want.scale};
    double rise = 0.16;
    // One that hardly does anything says little.
    const float opacity = std::max(r.opacity, r.does == Does::Blend ? 0.8f : 0.6f);
    auto sweep = [&](const Recipe& with, uint32_t color, double from, double to) {
        row.sweep({std::make_shared<const Recipe>(with), float(shown_size(r, row.h) * row.scale), opacity, 0, r.hard, r.flow}, color, rise, from, to);
    };
    if (r.does == Does::Erase) {
        row.prepare(0.6 * row.h, 0.55f, LIGHT, 0);  // something to rub out
        rise = 0.115;
    } else if (r.does == Does::Blend) {  // two colors to mix
        row.prepare(0.36 * row.h, 1, BLUE, rise, 0.5, 1);
        row.prepare(0.36 * row.h, 1, LIGHT, rise, 0, 0.5);
    } else if (is_wet(r.glaze)) {  // some paint to take along, as the brush itself lays it when it is full
        Recipe full = r;
        full.charge = full.attack = 1, full.dilution = 0;
        sweep(full, BLUE, 0.3, 0.42);
    }
    const bool lit = r.does == Does::Paint && !is_wet(r.glaze) && ((r.tip && r.tip_light > 0) || (r.grain && r.grain_light > 0));
    // The stroke is much smaller here than on the canvas. A grain that goes half of the way with it shows what it is, and is not too fine.
    if (lit) r.grain_scale *= std::sqrt(float(shown_size(r, row.h) * row.scale) / r.size);
    sweep(r, lit ? GRAY : LIGHT, 0, 1);

    Preview out{pixels_of(want.w, want.scale), pixels_of(want.h, want.scale), {}};
    out.pixels.resize(size_t(out.w) * size_t(out.h));
    const Sheet& sheet = row.drawing.layer().sheet;
    for (int y = 0; y < out.h; y++) {
        for (int x = 0; x < out.w; x += SIDE) {
            const Tile* tile = sheet.tile(0, {x / SIDE, y / SIDE});
            if (!tile) continue;
            const auto from = tile->pixels.begin() + y % SIDE * SIDE;
            std::copy(from, from + std::min(SIDE, out.w - x), out.pixels.begin() + long(y) * out.w + x);
        }
    }
    return out;
}

}  // namespace

double shown_size(const Recipe& r, double h) {
    // A soft one looks smaller than it is, unless its stamps add up until nothing of that is left. The stamps of a brush that
    // throws them about go farther than they are wide.
    const double soft = (1 - double(r.hard)) * (has_flow(r) ? 1 - double(r.flow) : 1);
    const double most = h * (r.does == Does::Erase ? 0.22 : r.tip ? 0.5 : 0.36 + 0.24 * soft) / (1 + double(r.lateral_jitter));
    const double size = double(r.size);
    return size / std::sqrt(1 + size * size / (most * most));
}

std::shared_ptr<const Preview> Previews::find(const Want& want) const {
    const auto it = kept_.find(key_of(want));
    return it == kept_.end() ? nullptr : it->second.preview;
}

bool Previews::paint(const std::vector<Want>& wanted) {
    std::vector<const Want*> missing;
    for (const Want& want : wanted)
        if (!kept_.contains(key_of(want))) missing.push_back(&want);
    const auto began = std::chrono::steady_clock::now();
    for (size_t from = 0; from < missing.size(); from += AT_ONCE) {
        if (from > 0 && std::chrono::steady_clock::now() - began > SPEND) return false;
        std::array<std::shared_ptr<const Preview>, AT_ONCE> made;
        const size_t many = std::min(AT_ONCE, missing.size() - from);
        share_out(many, [&](size_t i) { made[i] = std::make_shared<const Preview>(stroke_of(*missing[from + i])); });
        for (size_t i = 0; i < many; i++) kept_[key_of(*missing[from + i])] = {missing[from + i]->make, std::move(made[i])};
    }
    size_t bytes = 0;
    for (const auto& [key, k] : kept_) bytes += k.preview->pixels.size() * sizeof(uint32_t);
    if (!missing.empty() && bytes > MOST) {
        std::vector<uint64_t> seen;
        for (const Want& want : wanted) seen.push_back(key_of(want));
        std::erase_if(kept_, [&](const auto& k) { return std::find(seen.begin(), seen.end(), k.first) == seen.end(); });
    }
    return true;
}

}  // namespace app
