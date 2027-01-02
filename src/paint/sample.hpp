// What the loops over pixels share: how a picture is read, how a grain cuts into paint, and how strong a stamp is at each pixel
// of a tile. Only the .cpp files of the engine use this.
//
// All of them go through a row of a tile in blocks of eight pixels, one small step after the other. So there is one loop for
// each step, and not one for each brush that can be made of them.
#pragma once

#include <algorithm>
#include <cmath>
#include <array>
#include <optional>
#include <span>

#include "paint/cover.hpp"
#include "paint/eight.hpp"
#include "paint/point.hpp"
#include "paint/stamp.hpp"

namespace paint {

// Reads a picture for the pixels of a tile.
//
// It takes the smallest copy that is not smaller than what is drawn, and goes evenly between four of its texels. Shortly before
// the next copy is large enough, both are mixed, so that a tip that slowly gets smaller never jumps. Where a picture is
// squeezed in one direction, each pixel reads several places across it, and of a tip that is only a few pixels large it reads
// places all over itself. Otherwise thin and tiny tips would flicker.
class Reader {
public:
    // The place `at` of the tile lies on `texel`, and `way` times `scale` leads from there to all the others. Texels are those
    // of the first copy, counted from its corner. A grain `repeats`, and a tip has nothing around it.
    Reader(const Copies& of, bool repeats, const Turned& way, double scale, Point at, Point texel);

    // Takes `from` and `to` closer together, around the pixels of a row that see anything of a tip.
    void narrow(int y, int& from, int& to) const;
    // Eight pixels at a time, each from 0 to 1.
    void read(int y, int from, int to, float* out) const;

    // What a pixel gets that only sees white. It may be a little more than 1 for how the parts are rounded, but none gets more than that.
    float most_of_it() const;

    // A place in a pixel, from its middle, and how much of the pixel it stands for.
    struct Spot {
        Point at;
        double much = 0;
    };

private:
    // A place that every pixel reads, and how far it is from there to the one of the next pixel. In 1/65536 of a texel, and
    // without what is above 32 bits: that is where a grain repeats, and a tip never gets there.
    struct Place {
        const Copies::Level* of;
        uint32_t u, v, u_right, v_right, u_down, v_down;
        float share;  // of what the pixel gets
    };
    static constexpr int MOST = 8;  // places in a row across a pixel

    void find_lines(const std::array<double, 16>& ends);
    // Every pixel sees these places too, `spots` from its middle and about so many texels `apart`: `much` of what it gets. Makes the
    // `ends` of the tip wider, so that no pixel that sees any of it is beyond them.
    void add(const Copies& of, std::span<const Spot> spots, double apart, double much, std::array<double, 16>& ends);

    std::array<Place, 4 * MOST> places_;
    int count_ = 0;
    bool repeats_;
    int64_t x_, y_;      // the pixel that `Place::u` and `v` are for
    double u_, v_;       // the texel in its middle
    double xx_, xy_, yx_, yy_;
    double w_, h_;
    // Straight lines around all that there is to see of a tip: where each is in the row of `y_`, and how far it goes along that from one row
    // to the next. Pixels see nothing right of those on the right or left of the others, nor beside the rows from `top_` to `end_`.
    std::array<double, 8> left_, right_, steps_;
    double top_ = -1e18, end_ = 1e18;
};

// How a grain or a second brush acts on paint, see `Cut`: eight pixels at a time, `from` to `to` of a row. Each number of the
// grain first goes `times` and `plus`, for its brightness and contrast.
using Cutter = void (*)(float* paint, const float* grain, int from, int to, float depth, float times, float plus);
Cutter cutter(Cut cut);

// What a light hand leaves of `k` on paper that is so high: it reaches only the hills.
inline F8 on_hills(F8 k, F8 height, float deep) {
    const F8 depth = 1.0f - height;
    const F8 g = within((k * deep * 1.45f - depth) * 2.6f, all(0.0f), all(1.0f));
    return g * (0.3f + 0.7f * k);
}

// How far a circle goes to each side of its middle in a row that is `dy` from it, or less than 0 if not that far.
inline float half_width(float radius, float dy) {
    const float room = radius * radius - dy * dy;
    return room > 0 ? std::sqrt(room) : -1;
}

// The blocks of a row that lie as a whole between two places, by the middles of their pixels.
inline uint32_t within_row(float from, float to) {
    const int first = (int(std::ceil(std::min(std::max(from - 0.5f, 0.0f), float(SIDE)))) + 7) / 8;
    const int last = int(std::max(std::min(to + 0.5f, float(SIDE)), 0.0f)) / 8;
    return first < last ? Blocks::between(first * 8, last * 8) : 0;
}

// Those of some blocks of a row that are not `goal` or more everywhere.
inline uint32_t below(float goal, const float* row, uint32_t of) {
    uint32_t out = 0;
    Blocks::each_run(of, [&](int from, int to) {
        for (int x = from; x < to; x += Blocks::WIDE) out |= uint32_t(!is_all(load(row + x) >= goal)) << (x / Blocks::WIDE);
    });
    return out;
}

// What a half, a quarter ... of a stamp leaves where the whole one would leave `v`. Below 0 it is what two, four ... of them do.
inline F8 part(F8 v, int halvings) {
    for (int i = 0; i < halvings; i++) v = 1.0f - root(within(1.0f - v, all(0.0f), all(1.0f)));
    for (int i = halvings; i < 0; i++) v *= 2.0f - v;
    return v;
}

// The mean of a small tip over 4x4 places in each pixel.
inline F8 mean(const Tip& tip, F8 ux, float uy) {
    if (tip.square) return within(1.0f - (ux < 0.0f ? -ux : ux), all(0.0f), all(1.0f)) * std::max(1.0f - std::abs(uy), 0.0f);
    F8 sum = all(0.0f);
    for (int j = 0; j < 4; j++) {
        const float sy = uy + (float(j) * 0.25f - 0.375f);
        for (int i = 0; i < 4; i++) {
            const F8 sx = ux + (float(i) * 0.25f - 0.375f);
            sum += falloff(tip, root(sx * sx + sy * sy));
        }
    }
    return sum * (1.0f / 16.0f);
}

// Light and shade from a picture whose numbers are `m`: 0 where it is half white, up to `much` of the way to white, and as far down to
// black. And what that makes of paint whose channels go from 0 to 255.
inline F8 shade_of(F8 m, float much) { return (2.0f * within(m, all(0.0f), all(1.0f)) - 1.0f) * much; }
inline F8 shaded(F8 ink, F8 shade) { return shade > 0.0f ? ink + (255.0f - ink) * shade : ink + ink * shade; }

// The paint that is on a tile already, if stamps are left out on blocks that have `goal` of it everywhere.
struct Lies {
    const float* amount = nullptr;
    float goal = 0;
};

// How strong a stamp is at the pixels of a tile: its tip, cut by the grain that goes along with it, times `Stamp::gain`.
class Strength {
public:
    // With `rim` it also tells how deep inside of the stamp each pixel is.
    Strength(Patch on, const Kit& kit, const Stamp& stamp, double ox, double oy, bool rim = false);

    // Whether the tip or its grain is light and shade on the paint. `shade` has it for the row that `each` is in.
    bool shades() const { return tip_light_ > 0 || grain_light_ > 0; }
    F8 shade(int x) const { return load(shade_ + x); }

    // Goes through the pixels that the stamp is on, eight at a time and row by row. `f(at, much, deep)` gets where the first of them
    // is on the tile, and two numbers from 0 to 1 for each: how strong the stamp is, and how deep. Says whether there were any.
    template <class F> bool each(F f, const Lies& lies = {}) {
        bool any = false;
        for (int y = on_.y0; y < on_.y1; y++) {
            const uint32_t blocks = row(y, lies, any);
            Blocks::each_run(blocks, [&](int from, int to) {
                for (int x = from; x < to; x += 8)
                    if (const F8 much = load(much_ + x), deep = load(deep_ + x); !is_zero(U8(much) | U8(deep))) f(y * SIDE + x, much, deep);
            });
        }
        return any;
    }
    // No pixel gets more than this.
    float most_of_it() const {
        const float tip = tip_ ? tip_->most_of_it() : 1;
        return grain_ || gain_ != 1 ? std::max(tip, 1.0f) : tip;
    }
    // How strong it is at each pixel of one row, also where it is not at all.
    const float* all_of(int y);

private:
    // Works out the blocks of a row that the stamp does something to, and gives them. Tells if it is on `any` at all.
    uint32_t row(int y, const Lies& lies, bool& any);
    void round(int y, uint32_t blocks);
    void rim_of_round();
    void light_up(int y, int from, int to);

    Patch on_;
    std::optional<Reader> tip_, light_, depth_, grain_;
    Tip round_;
    float x_, y_;                              // the middle of a round tip
    float touch_ = 0, line_ = 1, deepest_ = 0;  // and how deep its places are, see `rim_of_round`
    Disc done_;
    Cutter cut_;
    float grain_depth_, grain_gain_, grain_lift_, gain_, tip_light_, grain_light_;
    bool rim_;
    alignas(32) float much_[SIDE], deep_[SIDE] = {}, shade_[SIDE];
};

}  // namespace paint
