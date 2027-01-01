#include <algorithm>
#include <set>

#include "doctest.h"
#include "paint/drawing.hpp"
#include "paint/library.hpp"

using namespace paint;

namespace {

const std::vector<Library::Shipped>& all() {
    static const std::vector<Library::Shipped> brushes = shipped_brushes();
    return brushes;
}
bool is_basic(const Library::Shipped& s) { return s.set == "Basics"; }

// Whether something about the stroke goes by how hard the pen is pressed.
bool goes_by_pressure(const Recipe& r) {
    return r.pressure_size != 0 || r.pressure_opacity != 0 || r.pressure_flow != 0 || r.pressure_bleed != 0 || r.pressure_roundness != 0 ||
           r.grain_depth_pressure != 0 || r.pressure_hue != 0 || r.pressure_saturation != 0 || r.pressure_brightness != 0 || r.pressure_second != 0;
}

// How many pixels are another color after a short stroke. There is paint of two colors to work on.
int changed_by(const Recipe& r, std::optional<float> pressure) {
    Drawing d;
    Recipe wide;
    wide.size = 200;
    const Brush under = fresh(std::make_shared<const Recipe>(wide));
    auto stroke = [&](const Brush& b, uint32_t color, Point from, Point to, std::optional<float> p, uint64_t at) {
        d.press(b, Colors(color, 0x20c040), Seen(1), {from.x, from.y, p, 0, at});
        for (int i = 1; i <= 40; i++) {
            const double t = i / 40.0;
            d.follow({from.x + t * (to.x - from.x), from.y + t * (to.y - from.y), p, 0, at + uint64_t(i) * 8'000'000});
            d.tick(at + uint64_t(i) * 8'000'000);
        }
        d.lift();
    };
    stroke(under, 0x3060d0, {100, 100}, {100, 400}, {}, 1'000'000'000);
    stroke(under, 0xe0a030, {300, 100}, {300, 400}, {}, 2'000'000'000);
    std::vector<uint32_t> before;
    for (int y = 0; y < 512; y += 2) for (int x = 0; x < 512; x += 2) before.push_back(d.pixel(x, y));
    stroke(fresh(std::make_shared<const Recipe>(r)), 0x101418, {60, 200}, {340, 300}, pressure, 3'000'000'000);
    int n = 0;
    size_t i = 0;
    for (int y = 0; y < 512; y += 2) for (int x = 0; x < 512; x += 2) n += before[i++] != d.pixel(x, y);
    return n;
}

}  // namespace

TEST_CASE("every brush that comes with the app has an id and a name of its own, and says what it is for") {
    std::set<std::string> ids, names;
    for (const Library::Shipped& s : all()) {
        INFO(s.id);
        CHECK(std::all_of(s.id.begin(), s.id.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; }));
        CHECK(ids.insert(s.id).second);
        CHECK(names.insert(s.make->name).second);
        CHECK(s.make->name.size() <= 22);  // more does not fit into the Brush panel
        if (is_basic(s)) continue;
        CHECK(!s.make->note.empty());
        CHECK(s.make->note.size() <= 90);
        CHECK(s.make->note.back() == '.');
    }
}

TEST_CASE("every brush that comes with the app paints, with a mouse and with a pen that is pressed lightly") {
    for (const Library::Shipped& s : all()) {
        INFO(s.id);
        CHECK(changed_by(*s.make, {}) > 100);
        CHECK(changed_by(*s.make, 0.4f) > 30);
    }
}

TEST_CASE("nothing is set in the brushes that come with the app that does nothing in them") {
    const Recipe fresh_one;
    for (const Library::Shipped& s : all()) {
        const Recipe& r = *s.make;
        CHECK(r.size >= r.least_size);
        CHECK(r.size <= r.most_size);
        if (is_basic(s)) continue;
        for (const Setting& what : settings()) {
            if (what.get(r) == what.get(fresh_one)) continue;
            const char* const why = what.idle(r);
            INFO(s.id, ": ", what.key, ": ", why ? why : "");
            CHECK(!why);
        }
        // Whoever has no pen gets something of that as well.
        if (goes_by_pressure(r)) CHECK_MESSAGE(r.mouse_pressure > 0, s.id);
    }
}
