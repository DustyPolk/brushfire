// Brushes to put into files: every setting at random within its limits.
#pragma once

#include <random>

#include "files/brushes.hpp"

namespace brush_samples {

inline paint::Recipe named(const std::string& name) {
    paint::Recipe r;
    r.name = name;
    return r;
}

inline paint::Picture dots(int w, int h, const std::string& name, unsigned seed = 1) {
    std::mt19937 random(seed);
    std::vector<uint8_t> px(size_t(w) * size_t(h));
    for (uint8_t& p : px) p = uint8_t(random());
    return std::make_shared<const paint::Gray>(w, h, std::move(px), name);
}

inline paint::Recipe any_recipe(std::mt19937& random, bool with_second = true) {
    const auto chance = [&] { return random() % 2 == 0; };
    const auto part = [&] { return float(random()) / float(std::mt19937::max()); };
    constexpr const char* NAMES[] = {"Ink", "", "A “quoted” \"name\"", "Back\\slash and 😀", "Weiß 線"};
    paint::Recipe r;
    r.name = NAMES[random() % 5];
    if (chance()) r.maker = NAMES[random() % 5];
    if (chance()) r.note = std::string("Two lines:\n") + NAMES[random() % 3 + 2];
    for (const paint::Setting& s : paint::settings())
        if (chance()) s.set(r, chance() ? s.least + (s.most - s.least) * part() : chance() ? s.least : s.most);
    if (r.least_size > r.most_size) std::swap(r.least_size, r.most_size);
    if (r.least_opacity > r.most_opacity) std::swap(r.least_opacity, r.most_opacity);
    if (chance()) r.pressure = paint::Bend({{0, part()}, {part(), part()}, {1, part()}});
    if (chance()) r.tip = dots(1 + int(random() % 40), 1 + int(random() % 40), NAMES[random() % 5], random() % 4);
    if (chance()) r.grain = dots(16, 16, "Grit", random() % 4);
    if (with_second && chance()) r.second = std::make_shared<const paint::Recipe>(any_recipe(random, false));
    return r;
}

inline files::Kept any_kept(std::mt19937& random) {
    files::Kept k{any_recipe(random), {}};
    if (random() % 2) k.origin = any_recipe(random);
    return k;
}

}  // namespace brush_samples
