// What a sheet holds, boiled down as section 24.2 says, to compare it with the present app.
#pragma once

#include <ostream>

#include "paint/sheet.hpp"

struct Print {
    uint64_t hash;
    size_t tiles;
    uint64_t alpha;
    paint::Area bounds;
    bool operator==(const Print&) const = default;
};

inline std::ostream& operator<<(std::ostream& o, const Print& p) {
    return o << "hash " << p.hash << ", tiles " << p.tiles << ", alpha " << p.alpha << ", bounds " << p.bounds.x0 << " "
             << p.bounds.y0 << " " << p.bounds.x1 << " " << p.bounds.y1;
}

inline Print print_of(const paint::Sheet& s) {
    Print out{0xcbf29ce484222325u, s.count(), 0, s.bounds().value_or(paint::Area{})};
    auto add = [&](uint64_t v) { out.hash = (out.hash ^ v) * 0x100000001b3u; };
    for (paint::Key k : s.sorted_keys()) {
        add(uint32_t(k.x));
        add(uint32_t(k.y));
        for (uint32_t p : s.tile(0, k)->pixels) {
            add(p);
            out.alpha += p >> 24;
        }
    }
    return out;
}
