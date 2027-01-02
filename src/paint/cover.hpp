// How much of each pixel of a tile a stroke covers, and what that does to the pixels.
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <vector>

#include "paint/sheet.hpp"
#include "paint/tip.hpp"

namespace paint {

// The loops over pixels go through a row in blocks of eight. This is any number of the blocks of a tile: a bit for each, and a word
// for each row.
class Blocks {
public:
    static constexpr int WIDE = 8;
    Blocks() = default;
    Blocks(Patch p) { add(p); }  // all that have a part in it

    void add(Patch p) {
        if (p.x0 < p.x1) for (int y = p.y0; y < p.y1; y++) add(y, between(p.x0, p.x1));
    }
    void add(int y, uint32_t some) {
        if (some == 0) return;
        rows_[size_t(y)] |= some;
        top_ = std::min(top_, y), end_ = std::max(end_, y + 1);
    }
    void add(int at) { add(at / SIDE, bit(at)); }  // the one that the pixel is in
    void operator|=(const Blocks& o) { for (int y = o.top_; y < o.end_; y++) add(y, o.row(y)); }
    bool has(int at) const { return row(at / SIDE) & bit(at); }
    uint32_t row(int y) const { return rows_[size_t(y)]; }
    bool none() const { return top_ >= end_; }
    int top() const { return top_; }  // none are above this row, or from `end` on
    int end() const { return end_; }
    int count() const;
    Patch box() const;  // the smallest patch that they are all in

    // Those of a row that are on the pixels from `from` up to `to`.
    static uint32_t between(int from, int to) { return ~0u << from / WIDE & ~0u >> (31 - (to - 1) / WIDE); }
    // Calls f(from, to) with the pixels of all blocks of a row that lie side by side, or f(y, from, to) for every row.
    template <class F> static void each_run(uint32_t some, F f) {
        while (some != 0) {
            const int from = std::countr_zero(some), many = std::countr_one(some >> from);
            f(from * WIDE, (from + many) * WIDE);
            some &= ~(uint32_t((uint64_t(1) << many) - 1) << from);
        }
    }
    template <class F> void each_run(F f) const {
        for (int y = top_; y < end_; y++) each_run(row(y), [&](int from, int to) { f(y, from, to); });
    }

private:
    static uint32_t bit(int at) { return 1u << (at % SIDE / WIDE); }
    std::array<uint32_t, SIDE> rows_ = {};
    int top_ = SIDE, end_ = 0;
};
static_assert(SIDE / Blocks::WIDE == 32);

struct Dab {  // on a tile
    float x, y;
    Tip tip;
    float flow, opacity;
    int halvings = 0;  // it is a half, a quarter ... of a dab: two halves on one place come to the whole
    bool light = false;  // there is only as much as of the strongest dab, however many there are
};
struct Disc { float x = 0, y = 0, radius = 0; };  // a part of a tile that needs no more, none if the radius is 0

// The blocks of a row, from `from` up to `to`, that are not the same bit for bit.
uint32_t different(const float* row, const float* other, int from, int to);

// What stamps that go one after the other change on a tile with planes of AREA numbers each, and how it was before.
struct Marks {
    Blocks changed;
    bool ahead = false;            // what is laid now will be taken back
    std::vector<int> places = {};  // then the blocks that it has changed, and what was there, plane by plane
    std::vector<float> were = {};

    void go_ahead() { ahead = true, changed = {}, places.clear(), were.clear(); }
    void take_back(float* planes);
    // Before a block of `many` planes is written.
    void touch(const float* planes, int many, int at) {
        if (ahead && !changed.has(at)) save(planes, many, at);
        changed.add(at);
    }

private:
    void save(const float* planes, int many, int at);
};

// Adds a dab: each pixel goes `tip * flow` of the way toward the opacity, and never beyond it. What is in `done` is
// covered that much already and is left alone. Says whether the dab is on this tile.
bool lay_dab(float* amount, Patch on, const Dab& dab, Disc done);

struct Paper {  // none if `grain` is null
    const float* grain = nullptr;
    float deep = 0;
};
struct Noise { uint32_t x, y, seed; };  // where the tile is on the canvas, and another seed for each stroke

// Paints some blocks. `before` is empty if there was no tile. `paint` 0 rubs out. A locked layer `keeps` its alpha.
// With `noise`, a pixel between two levels goes to one or the other by a pattern, so that soft paint has no bands. The
// alpha of `beside` holds paint off, all of it at 255.
void blend(uint32_t* to, const Pixels& before, const float* amount, const Blocks& on, uint32_t paint, float opacity, bool keeps,
           Paper paper = {}, const Noise* noise = nullptr, const uint32_t* beside = nullptr);

}  // namespace paint
