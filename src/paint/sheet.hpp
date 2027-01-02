// The canvas: square tiles of pixels, kept only where something has been painted, so it has no edges.
//
// For looking at it from far away there are smaller copies. Level 0 is the canvas itself, and each level after it shows
// the one before at half the size. A copy is brought up to date only when it is looked at.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace paint {

constexpr int SIDE = 256, AREA = SIDE * SIDE, LEVELS = 6;

// The column and row of a tile: x >> 8 and y >> 8 of a pixel. In order they go by row, then by column.
struct Key {
    int32_t x = 0, y = 0;
    bool operator==(const Key&) const = default;
    bool operator<(const Key& o) const { return y != o.y ? y < o.y : x < o.x; }
};
struct KeyHash {
    size_t operator()(Key k) const {
        uint64_t h = (uint64_t(uint32_t(k.x)) << 32 | uint32_t(k.y)) * 0x9e3779b97f4a7c15u;
        return size_t(h ^ (h >> 32));
    }
};

// A part of a tile.
// port: coverage
struct Patch {
    int x0, y0, x1, y1;
    bool operator==(const Patch&) const = default;
};
constexpr Patch NOTHING{SIDE, SIDE, 0, 0}, ALL{0, 0, SIDE, SIDE};
inline Patch joined(Patch a, Patch b) {
    return {std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1)};
}
inline Patch common(Patch a, Patch b) {  // what is in both
    const Patch p{std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
    return p.x0 < p.x1 && p.y0 < p.y1 ? p : NOTHING;
}

using Pixels = std::vector<uint32_t>;  // AREA pixels, row by row, or empty for "no tile"

struct Tile {
    Pixels pixels = {};
    uint64_t rev = 0;  // new whenever the pixels change
    // What may be different from how it was at an earlier `rev`, so that whoever has a copy need not take all of it again. All of it if that
    // is not known, as for a tile that was gone in between.
    Patch since(uint64_t earlier) const;
    void note(uint64_t now, Patch on);  // that the pixels have changed there

private:
    struct Change { uint64_t rev = 0; Patch on = ALL; };
    std::array<Change, 4> last_ = {};  // the newest first. Whoever looks less often takes all
};
struct Old {  // what a tile held, to put it back
    Key key;
    Pixels pixels;
};

struct Area {  // half open: up to but not including x1, y1
    int64_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool operator==(const Area&) const = default;
    Area with(Area b) const;                 // the smallest area that holds both
    bool meets(Area b) const;                // whether something is in both
};

class Sheet {
public:
    // The tiles that have something on them, in no order that means anything.
    std::vector<Key> keys() const;
    // The same by row, then column.
    std::vector<Key> sorted_keys() const;
    size_t count() const { return levels_[0].size(); }

    // A tile of the canvas, or of a smaller copy once `refresh` has seen to it. nullptr where nothing is painted.
    const Tile* tile(int level, Key key) const {
        auto it = levels_[level].find(key);
        return it == levels_[level].end() ? nullptr : &it->second;
    }
    uint32_t pixel(int64_t x, int64_t y) const;

    // Lets `change(uint32_t*)` paint on a tile, which is made first if there is none.
    template <class F> void edit(Key key, F&& change) {
        change(open(key));
        mark(key, ALL);
    }
    // The same in two steps: gives the tile to paint on, and is told afterwards where that has changed it.
    uint32_t* open(Key key);
    void mark(Key key, Patch on);
    // Puts other pixels in a tile's place and gives back the ones that were there. No pixels means no tile.
    Pixels exchange(Key key, Pixels pixels);
    // What a tile holds now, to put it back later.
    Old copy_of(Key key) const;

    // Brings a tile of a smaller copy up to date with the canvas.
    void refresh(int level, Key key);

    std::optional<Area> bounds() const;  // the smallest area with every pixel that is not 0
    size_t weight() const;               // the tiles of all levels together

private:
    void fall_behind(Key key, Patch on);

    std::unordered_map<Key, Tile, KeyHash> levels_[LEVELS];
    std::unordered_map<Key, Patch, KeyHash> stale_[LEVELS];  // the tiles that have fallen behind the level below, and where
    uint64_t clock_ = 0;
};

// Whether nothing shows of these pixels.
bool is_blank(std::span<const uint32_t> pixels);

}  // namespace paint
