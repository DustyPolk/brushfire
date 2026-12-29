// A piece of a layer that was taken up, to be moved, stretched and turned until it is set down.
//
// The layer does not change before the piece is pulled for the first time. After that, its tiles are put together anew
// after every change: from what they hold without the piece, and from the piece as it was at first. So however often it
// is changed, it is blurred only once, and if it goes back to where it was, every pixel is as before.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

#include "paint/bits.hpp"
#include "paint/pose.hpp"
#include "paint/sheet.hpp"
#include "paint/tries.hpp"

namespace paint {

// Pixels in rows, with an empty one next to them on every side, so that their edges can be soft.
struct Piece {
    size_t w, h;
    std::vector<uint32_t> pixels;  // (w + 2) * (h + 2)
    static Piece blank(size_t w, size_t h) { return {w, h, std::vector<uint32_t>((w + 2) * (h + 2))}; }
    uint32_t& at(size_t x, size_t y) { return pixels[(y + 1) * (w + 2) + x + 1]; }
    uint32_t at(size_t x, size_t y) const { return pixels[(y + 1) * (w + 2) + x + 1]; }
};

struct Lifted {
    // Takes up all that a layer holds in a box, or only the part of that which is marked. None if there is nothing.
    static std::optional<Lifted> from(const Sheet& s, Area box, const Bits* marked);

    bool has_moved() const { return poses.now != first; }
    // Makes the layer look the way it does with the piece where it is now, or without it.
    void show(Sheet& sheet, bool there);

    struct Small { size_t across, down; Piece piece; };  // the piece at half its width some times, and half its height

    Piece piece;
    Area home;   // where it was taken from
    Pose first;  // the same as a pose
    Tries<Pose> poses;
    bool stale = false;  // the layer does not show it where it is now
    bool rough = false;  // it is only shown roughly, as the hand still pulls at it
    std::optional<Small> small = {};
    std::map<Key, Pixels> before = {};  // what the tiles held that it was ever on. No pixels where there was no tile
    std::map<Key, Pixels> rest = {};    // what the tiles that it was taken from hold without it
    std::vector<Key> on = {};           // the tiles that it is on now
};

// The pixels of a box whose middles are inside of a line that goes through some places and back to the first one. What it
// goes around more than once is inside as well.
Bits inside(std::span<const Point> places, Area box);

// Makes a tile hold a piece in some pose, and nothing else. `w` and `h` are how big it was before it was halved `across`
// and `down` times. A `rough` one takes the nearest pixels as they are. Says whether any of it is there.
bool draw_piece(const Piece& p, size_t across, size_t down, size_t w, size_t h, const Pose& pose, bool rough, Key key, uint32_t* to);

}  // namespace paint
