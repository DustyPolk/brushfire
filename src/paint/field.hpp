// What the tips and grains of the app are made with: noise, blur, curves and little shapes.
//
// All of it uses only + - * / and square roots. They come out the same on every computer, and so do the pictures.
// The names are plain ones that others may want as well, so they have a namespace of their own.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "paint/chance.hpp"
#include "paint/point.hpp"

namespace paint::formulas {

constexpr int WIDE = 512;  // the side of a picture in pixels

// A number for each place of a square, row by row. Whatever goes over one of its sides comes in again on the other one.
struct Field {
    int side;  // 2^n
    std::vector<float> at;

    explicit Field(int s = WIDE, float all = 0) : side(s), at(size_t(s) * size_t(s), all) {}
    float* row(int y) { return at.data() + size_t(y) * size_t(side); }
    const float* row(int y) const { return at.data() + size_t(y) * size_t(side); }
    int inside(int a) const { return a & (side - 1); }  // where a row or a column is that lies beyond a side
    float get(int x, int y) const { return row(inside(y))[inside(x)]; }
};

// Calls what(number, x, y, i) for all of them: x and y go from -1 to 1, and i is the index.
template <class F> void each(Field& f, F what) {
    const float step = 2.0f / float(f.side);
    size_t i = 0;
    for (int row = 0; row < f.side; row++) {
        const float y = (float(row) + 0.5f) * step - 1;
        for (int column = 0; column < f.side; column++, i++) what(f.at[i], (float(column) + 0.5f) * step - 1, y, i);
    }
}
// Calls what(number, dx, dy) for those that are nearer than `reach` to a place. All of it is in pixels.
template <class F> void around(Field& f, Point middle, double reach, F what) {
    const int x0 = int(std::floor(middle.x - reach)), x1 = int(std::floor(middle.x + reach)) + 1;
    const int y0 = int(std::floor(middle.y - reach)), y1 = int(std::floor(middle.y + reach)) + 1;
    for (int y = y0; y < y1; y++) {
        float* const row = f.row(f.inside(y));
        const float dy = float(y + 0.5 - middle.y);
        for (int x = x0; x < x1;) {
            // As far as the side, and then on from the other one.
            const int start = f.inside(x), count = std::min(x1 - x, f.side - start);
            const float dx = float(x + 0.5 - middle.x);
            for (int i = 0; i < count; i++) what(row[start + i], dx + float(i), dy);
            x += count;
        }
    }
}

inline float held(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }  // between 0 and 1
inline float mixed(float a, float b, float t) { return a + (b - a) * t; }
inline float eased(float t) {
    t = held(t);
    return t * t * (3 - 2 * t);
}
inline float eased(float from, float to, float v) { return eased((v - from) / (to - from)); }
inline float far(float x, float y) { return std::sqrt(x * x + y * y); }

// Numbers by chance, one after the other, and the same ones for the same seed. Never take two of them in one expression:
// compilers do not agree on which part of it comes first.
class Dice {
public:
    explicit Dice(uint32_t seed) : seed_(seed) {}
    float roll() { return chance(seed_, next_++, Luck::Gap); }  // from 0 to 1
    float roll(float from, float to) { return from + (to - from) * roll(); }
    float swing() {  // around 0, and seldom beyond -1 and 1
        const float a = roll(), b = roll(), c = roll();
        return a + b + c - 1.5f;
    }

private:
    uint32_t seed_, next_ = 0;
};

// Two kinds of noise, both around 0 with a spread of 1.
// This one has so many hills and valleys from side to side, and finer ones on top: each time half as wide and half as high.
Field noise(int across, int down, int times, uint32_t seed, int side = WIDE);
// This one has bumps about so many pixels wide, in no order at all.
Field bumps(double across, double down, uint32_t seed);

struct Part {
    float much;
    Field field;
};
Field sum(std::initializer_list<Part> parts);       // so much of each of them
void soften(Field& f, double across, double down);  // a blur, so many pixels wide
void balance(Field& f);                             // to a mean of 0 and a spread of 1
void even(Field& f);                                // to the numbers from 0 to 1, all of them as often
// To the whole range from 0 to 1 with a mean of a half. The share `lost` is cut off at each end, because a few very high and
// very low ones would take up most of the range.
void settle(Field& f, float lost);
// Each place looks for its number elsewhere, `dx` and `dy` times `by` pixels away.
Field bent(const Field& f, const Field& dx, const Field& dy, float by);
// Solid where the numbers are above 0, with an outline about so many pixels wide.
void cut_out(Field& f, float wide = 1.2f);
// Moved and stretched, so that its weight is in the middle and it touches the sides.
Field fitted(const Field& f);

// Points that are strewn about, one in each cell. For each place: how far away the nearest one and the next one are, in cells,
// and which one is the nearest.
struct Cells {
    Field first, second;
    std::vector<uint32_t> which;
};
Cells cells(int across, uint32_t seed);
// How many pixels it is to the rim of the nearest hole, and below 0 inside of one. There is a hole in each cell, and each
// number says how many cells there are from side to side. The radius of the biggest holes is `most` of a cell.
Field holes(std::initializer_list<int> counts, float most, uint32_t seed);

// Shapes, with places and sizes in pixels. Where they meet, the stronger one stays.
void spot(Field& f, Point at, float radius, float strength, float soft = 1.2f);
struct LineEnd {
    Point at;
    float wide, strength;
};
void line(Field& f, const LineEnd& from, const LineEnd& to, float soft = 1.2f);

}  // namespace paint::formulas
