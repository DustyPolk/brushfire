// An area of the canvas that was selected, so that paint only goes there. Its edges are soft within a pixel.
//
// It is kept as the lines that were drawn around it. What that comes to on a tile is only worked out where somebody
// looks, so an area may be as large as it likes.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include "paint/bits.hpp"
#include "paint/point.hpp"
#include "paint/sheet.hpp"

namespace paint {

// What becomes of an area when another one is drawn.
enum class Joins { New, Add, Take };

class Stencil {
public:
    // A tile of it. The pixels are only there if `some` of the tile is inside: black that hides what is outside, so its
    // alpha is 0 in the area and 255 beside it.
    enum class Much { None, Some, All };
    struct Part {
        Much much = Much::None;
        Pixels pixels = {};
    };

    // The line goes back to the first place. What it goes around more than once is inside as well.
    void join(std::vector<Point> around, Joins how);
    void invert();
    // A tile as it is seen at a level, like that of a sheet. It stays where it is until the area changes.
    const Part& part(int level, Key key) const;
    bool has(int64_t x, int64_t y) const;    // at least half of a pixel
    bool is_empty() const;
    std::optional<Area> bounds() const;      // none if it goes on without an end
    Bits marks(Area box) const;              // the pixels of a box whose middles are inside

private:
    struct Turn {  // one after the other, these make the area out of nothing
        enum { Add, Take, Invert } what;
        std::vector<Point> around = {};
    };
    struct Site {
        int level;
        Key key;
        bool operator==(const Site&) const = default;
    };
    struct SiteHash {
        size_t operator()(const Site& s) const { return KeyHash()(s.key) ^ size_t(uint64_t(s.level + 1) * 0x9e3779b97f4a7c15u); }
    };
    Part made(int level, Key key) const;
    Much gathered(int level, Key key, std::vector<float>& in) const;
    bool is_anything(int level, Key key) const;

    std::vector<Turn> turns_;
    mutable std::unordered_map<Site, Part, SiteHash> parts_;
};

}  // namespace paint
