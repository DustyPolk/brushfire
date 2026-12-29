#include "paint/sheet.hpp"

#include <algorithm>

namespace paint {

namespace {

constexpr int HALF = SIDE / 2;
constexpr uint32_t PAIR = 0x00ff00ff;  // two channels of a pixel with room above each to add in

// Draws a tile at half its size into a quarter of another.
void shrink(const uint32_t* from, uint32_t* to) {
    for (int y = 0; y < HALF; y++) {
        const uint32_t* up = from + y * 2 * SIDE;
        const uint32_t* low = up + SIDE;
        uint32_t* out = to + y * SIDE;
        for (int x = 0; x < HALF; x++) {
            uint32_t a = up[x * 2], b = up[x * 2 + 1], c = low[x * 2], d = low[x * 2 + 1];
            // Red and blue, then green and alpha: the mean of four, rounded.
            uint32_t rb = (a & PAIR) + (b & PAIR) + (c & PAIR) + (d & PAIR) + 0x00020002u;
            uint32_t ga = ((a >> 8) & PAIR) + ((b >> 8) & PAIR) + ((c >> 8) & PAIR) + ((d >> 8) & PAIR) + 0x00020002u;
            out[x] = ((rb >> 2) & PAIR) | (((ga >> 2) & PAIR) << 8);
        }
    }
}

}  // namespace

Area Area::with(Area b) const {
    return {std::min(x0, b.x0), std::min(y0, b.y0), std::max(x1, b.x1), std::max(y1, b.y1)};
}
bool Area::meets(Area b) const { return x0 < b.x1 && b.x0 < x1 && y0 < b.y1 && b.y0 < y1; }

std::vector<Key> Sheet::keys() const {
    std::vector<Key> out;
    out.reserve(levels_[0].size());
    for (const auto& [key, tile] : levels_[0]) out.push_back(key);
    return out;
}

std::vector<Key> Sheet::sorted_keys() const {
    std::vector<Key> out = keys();
    std::sort(out.begin(), out.end());
    return out;
}

uint32_t Sheet::pixel(int64_t x, int64_t y) const {
    const Tile* t = tile(0, {int32_t(x >> 8), int32_t(y >> 8)});
    return t ? t->pixels[size_t((y & 255) * SIDE + (x & 255))] : 0;
}

uint32_t* Sheet::open(Key key) {
    Tile& t = levels_[0][key];
    if (t.pixels.empty()) t.pixels.assign(AREA, 0);
    t.rev = ++clock_;
    return t.pixels.data();
}

void Sheet::mark(Key k) {
    for (int level = 1; level < LEVELS; level++) {
        k = {k.x >> 1, k.y >> 1};
        // Whatever is above a stale tile is stale already.
        if (!stale_[level].insert(k).second) return;
    }
}

Pixels Sheet::exchange(Key key, Pixels pixels) {
    ++clock_;
    Pixels were;
    auto it = levels_[0].find(key);
    if (it != levels_[0].end()) were = std::move(it->second.pixels);
    if (!pixels.empty()) levels_[0].insert_or_assign(key, Tile{std::move(pixels), clock_});
    else if (it != levels_[0].end()) levels_[0].erase(it);
    mark(key);
    return were;
}

Old Sheet::copy_of(Key key) const {
    const Tile* t = tile(0, key);
    return {key, t ? t->pixels : Pixels{}};
}

void Sheet::refresh(int level, Key key) {
    if (level == 0 || stale_[level].erase(key) == 0) return;
    Key from[4];
    const Tile* parts[4];
    bool any = false;
    for (int i = 0; i < 4; i++) {
        from[i] = {key.x * 2 + (i & 1), key.y * 2 + (i >> 1)};
        refresh(level - 1, from[i]);
        parts[i] = tile(level - 1, from[i]);
        any = any || parts[i];
    }
    if (!any) {
        levels_[level].erase(key);
        return;
    }
    Tile& t = levels_[level][key];
    if (t.pixels.empty()) t.pixels.assign(AREA, 0);
    for (int i = 0; i < 4; i++) {
        uint32_t* at = t.pixels.data() + (i >> 1) * HALF * SIDE + (i & 1) * HALF;
        if (parts[i]) shrink(parts[i]->pixels.data(), at);
        else
            for (int y = 0; y < HALF; y++) std::fill_n(at + y * SIDE, HALF, 0u);
    }
    t.rev = ++clock_;
}

std::optional<Area> Sheet::bounds() const {
    std::optional<Area> all;
    for (const auto& [k, t] : levels_[0]) {
        const int64_t ox = int64_t(k.x) * SIDE, oy = int64_t(k.y) * SIDE;
        for (int y = 0; y < SIDE; y++) {
            const uint32_t* row = t.pixels.data() + y * SIDE;
            int first = 0, last = SIDE - 1;
            while (first < SIDE && row[first] == 0) first++;
            if (first == SIDE) continue;
            while (row[last] == 0) last--;
            Area here{ox + first, oy + y, ox + last + 1, oy + y + 1};
            all = all ? all->with(here) : here;
        }
    }
    return all;
}

size_t Sheet::weight() const {
    size_t n = 0;
    for (const auto& level : levels_) n += level.size();
    return n;
}

bool is_blank(std::span<const uint32_t> pixels) {
    return std::all_of(pixels.begin(), pixels.end(), [](uint32_t p) { return p == 0; });
}

}  // namespace paint
