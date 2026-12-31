// Stone: grains that are light and shade. They lie still on the canvas and go on over their sides without a seam.
//
// Each one is made as a surface with heights first. Then light falls on it from the upper left, and what stands out casts a shadow.
#include <algorithm>
#include <cmath>
#include <vector>

#include "paint/makers.hpp"
#include "paint/numbers.hpp"
#include "paint/turns.hpp"

namespace paint::formulas {

namespace {

constexpr int BIG = 2 * WIDE;

// Tools

// Adds so much of a field that may be smaller. It is laid side by side, and begins `right` and `down` pixels further on.
void add(Field& f, const Field& small, float much, int right = 0, int down = 0) {
    for (int y = 0; y < f.side; y++) {
        float* const to = f.row(y);
        const float* const from = small.row(small.inside(y + down));
        for (int x = 0; x < f.side;) {
            const int start = small.inside(x + right), count = std::min(f.side - x, small.side - start);
            for (int i = 0; i < count; i++) to[x + i] += from[start + i] * much;
            x += count;
        }
    }
}

// Takes the corners off that are only a pixel big. Each place gets so much of the ones beside it.
void calm(Field& f, float much) {
    const int side = f.side;
    const float own = 1 - 2 * much;
    std::vector<float> first(f.row(0), f.row(0) + side), before(f.row(side - 1), f.row(side - 1) + side), now(size_t(side), 0.0f);
    for (int y = 0; y < side; y++) {
        float* const row = f.row(y);
        const float* const below = y + 1 < side ? f.row(y + 1) : first.data();
        std::copy(row, row + side, now.begin());
        for (int x = 0; x < side; x++) row[x] = own * now[size_t(x)] + much * (before[size_t(x)] + below[x]);
        std::swap(before, now);
    }
    for (int y = 0; y < side; y++) {
        float* const row = f.row(y);
        std::copy(row, row + side, now.begin());
        const float* const n = now.data();
        row[0] = own * n[0] + much * (n[side - 1] + n[1]);
        for (int x = 1; x + 1 < side; x++) row[x] = own * n[x] + much * (n[x - 1] + n[x + 1]);
        row[side - 1] = own * n[side - 1] + much * (n[side - 2] + n[0]);
    }
}

// The same laid side by side, on a big picture.
Field spread(const Field& f) {
    Field out(BIG);
    add(out, f, 1);
    return out;
}

struct Light {
    float steep = 1;    // how much of the slopes one sees: higher ones have more contrast
    float drop = 1;     // how fast a shadow comes down, in heights to a row. Less makes longer ones
    float soft = 2;     // how far below the edge of a shadow it is dark, in heights
    float shadow = 0.6f;
    float glance = 0.55f;  // how flat the light comes in: at 0 it comes from above the picture
    float rise = 0;        // one looks down a little, so the top of what stands out is seen: a row of it for so many heights. 0 for none
    float top = 0.35f;     // how much brighter that is
};
// How bright a slope is. It goes up so much to the right and down the picture: the light comes from the upper left.
struct Glance {
    float x, y, up;
    explicit Glance(float glance) : x(0.64f * glance), y(0.768f * glance), up(std::sqrt(1 - glance * glance)) {}
    float on(float sx, float sy) const { return std::max((sx * x + sy * y + up) / std::sqrt(1 + sx * sx + sy * sy), 0.0f); }
};
// How deep each place lies in the shadow of what is to the upper left of it, from 0 to 1. Heights are in pixels.
Field shadows(const Field& high, const Light& l) {
    const int side = high.side;
    Field out(side);
    // The height of the shadow over each place of a row. It comes from the row above, and most of it from the left.
    std::vector<float> over(size_t(side) + 1, -1e9f), next(size_t(side) + 1);
    constexpr int BEFORE = 64;  // rows that shadows may come from at the lower side
    for (int y = -BEFORE; y < side; y++) {
        const float* const h = high.row(high.inside(y));
        float* const to = out.row(out.inside(y));
        over[0] = over[size_t(side)];
        const float* const o = over.data();
        float* const n = next.data() + 1;
        for (int x = 0; x < side; x++) {
            const float line = mixed(o[x + 1], o[x], 0.75f) - l.drop;
            n[x] = std::max(h[x], line);
            to[x] = held((line - h[x]) / l.soft);
        }
        std::swap(over, next);
    }
    return out;
}
// How bright each place of a surface is, from 0 to 1 and a little more.
Field lit(const Field& high, const Light& l) {
    const int side = high.side;
    const Glance light(l.glance);
    Field out = shadows(high, l);
    std::vector<float> back(high.row(side - 1), high.row(side - 1) + side);
    for (int y = 0; y < side; y++) {
        const float *const h = high.row(y), *const above = high.row(high.inside(y - 1)), *const below = high.row(high.inside(y + 1));
        float* const to = out.row(y);
        auto bright = [&](int x, float left, float right) {
            to[x] = light.on((right - left) * 0.5f * l.steep, (below[x] - above[x]) * 0.5f * l.steep) * (1 - l.shadow * to[x]);
        };
        bright(0, h[side - 1], h[1]);
        for (int x = 1; x + 1 < side; x++) bright(x, h[x - 1], h[x + 1]);
        bright(side - 1, h[side - 2], h[0]);
        if (!(l.rise > 0)) continue;
        float* const b = back.data();
        for (int x = 0; x < side; x++) {
            const float line = b[x] + l.rise;
            to[x] += l.top * held((h[x] - line) * 0.4f);
            b[x] = std::min(h[x], line);
        }
    }
    return out;
}

// Pieces that a surface is broken into. Each one is a polygon without dents. Together they fill a square that goes on over its sides.
struct Edge {
    float a, b, c;  // a * x + b * y + c is how far inside of the piece a place is, in pixels
    float gap;      // so far from it the piece ends
};
struct Piece {
    std::vector<Point> corners;
    std::vector<float> gaps;  // of the edge from each corner to the next one
    float lean_x = 0, lean_y = 0, high = 0;  // its plane, and how high that is in the middle
};
Point middle_of(const Piece& p) {
    Point all;
    double area = 0;
    for (size_t i = 0; i < p.corners.size(); i++) {
        const Point a = minus(p.corners[i], p.corners[0]), b = minus(p.corners[(i + 1) % p.corners.size()], p.corners[0]);
        const double w = cross(a, b);
        all = plus(all, times(plus(a, b), w / 3));
        area += w;
    }
    return plus(p.corners[0], times(all, 1 / std::max(area, 1e-9)));
}
double area_of(const Piece& p) {
    double area = 0;
    for (size_t i = 0; i < p.corners.size(); i++) area += cross(p.corners[i], p.corners[(i + 1) % p.corners.size()]);
    return area / 2;
}
// How round it is: its area for the way around it.
double round_as(const Piece& p) {
    double around = 1e-9;
    for (size_t i = 0; i < p.corners.size(); i++) {
        const Point way = minus(p.corners[(i + 1) % p.corners.size()], p.corners[i]);
        around += std::sqrt(dot(way, way));
    }
    return area_of(p) / (around * around);
}
// What is left of a piece on the right side of a line that goes through `at`. The new edge has this gap.
Piece half_of(const Piece& p, Point at, Point way, float gap) {
    Piece out = p;
    out.corners.clear();
    out.gaps.clear();
    for (size_t i = 0; i < p.corners.size(); i++) {
        const Point a = p.corners[i], b = p.corners[(i + 1) % p.corners.size()];
        const double da = cross(way, minus(a, at)), db = cross(way, minus(b, at));
        if (da >= 0) out.corners.push_back(a), out.gaps.push_back(p.gaps[i]);
        if ((da >= 0) == (db >= 0)) continue;
        out.corners.push_back(plus(a, times(minus(b, a), da / (da - db))));
        out.gaps.push_back(da >= 0 ? gap : p.gaps[i]);
    }
    return out;
}
// Cells around points that are strewn about, `across` times `across` of them.
std::vector<Piece> broken(int across, int side, float gap, Dice& dice) {
    std::vector<Point> at;
    const double cell = double(side) / across;
    for (int y = 0; y < across; y++)
        for (int x = 0; x < across; x++) {
            const float dx = dice.roll(-0.4f, 0.4f), dy = dice.roll(-0.4f, 0.4f);
            at.push_back({(x + 0.5 + double(dx)) * cell, (y + 0.5 + double(dy)) * cell});
        }
    std::vector<Piece> out;
    for (int y = 0; y < across; y++)
        for (int x = 0; x < across; x++) {
            const Point me = at[size_t(y * across + x)];
            const double far_off = 1.5 * cell;
            const Point one{far_off, far_off}, other{far_off, -far_off};
            Piece p{{minus(me, one), plus(me, other), plus(me, one), minus(me, other)}, {gap, gap, gap, gap}};
            // Those further away are never next to it.
            for (int j = y - 2; j <= y + 2; j++)
                for (int k = x - 2; k <= x + 2; k++) {
                    if (j == y && k == x) continue;
                    const Point it = at[size_t((j + across) % across * across + (k + across) % across)];
                    const double over = k < 0 ? -side : k >= across ? side : 0, under = j < 0 ? -side : j >= across ? side : 0;
                    const Point off = minus(plus(it, {over, under}), me);
                    p = half_of(p, plus(me, times(off, 0.5)), {-off.y, off.x}, gap);
                }
            out.push_back(std::move(p));
        }
    return out;
}
// How far inside of its piece each place is, in pixels, and which one that is. `dx` and `dy` bend the edges by so many pixels.
struct Broken {
    Field deep;
    std::vector<uint16_t> which;
};
Broken laid_out(const std::vector<Piece>& pieces, int side, const Field& dx, const Field& dy, float by, float round) {
    Broken out{Field(side, -1e9f), std::vector<uint16_t>(size_t(side) * size_t(side))};
    std::vector<float> in(size_t(side) * 2);
    for (size_t k = 0; k < pieces.size(); k++) {
        const Piece& p = pieces[k];
        std::vector<Edge> edges;
        double top = 1e9, low = -1e9;
        for (size_t i = 0; i < p.corners.size(); i++) {
            const Point a = p.corners[i], way = minus(p.corners[(i + 1) % p.corners.size()], a);
            const double long_ = std::sqrt(dot(way, way));
            top = std::min(top, a.y), low = std::max(low, a.y);
            if (long_ < 0.01) continue;
            const Point n = times(Point{-way.y, way.x}, 1 / long_);
            edges.push_back({float(n.x), float(n.y), float(-dot(n, a)), p.gaps[i]});
        }
        const float room = by * 3 + 2;
        for (int y = int(std::floor(top - double(room))); y <= int(std::floor(low + double(room))); y++) {
            // The part of the row that can be in the piece.
            float from = -1e9f, to = 1e9f;
            for (const Edge& e : edges) {
                const float rest = e.b * (float(y) + 0.5f) + e.c + room;
                if (e.a > 1e-6f) from = std::max(from, -rest / e.a);
                else if (e.a < -1e-6f) to = std::min(to, -rest / e.a);
                else if (rest < 0) to = -1e9f;
            }
            if (!(from < to)) continue;
            const int row = out.deep.inside(y);
            for (int x = int(std::floor(from)); x <= int(std::floor(to));) {
                const int start = out.deep.inside(x), count = std::min(int(std::floor(to)) + 1 - x, side - start);
                const float *const wx = dx.row(dx.inside(y)) + start, *const wy = dy.row(dy.inside(y)) + start;
                float *const d = in.data(), *const best = out.deep.row(row) + start;
                std::fill(d, d + count, 1e9f);
                for (const Edge& e : edges) {
                    const float rest = e.a * (float(x) + 0.5f) + e.b * (float(y) + 0.5f) + e.c - e.gap;
                    for (int i = 0; i < count; i++) {
                        const float v = e.a * (float(i) + wx[i] * by) + e.b * wy[i] * by + rest, near = std::max(round - std::abs(v - d[i]), 0.0f);
                        d[i] = std::min(d[i], v) - near * near / (4 * round);
                    }
                }
                uint16_t* const which = out.which.data() + size_t(row) * size_t(side) + start;
                for (int i = 0; i < count; i++) {
                    const bool mine = d[i] > best[i];
                    best[i] = mine ? d[i] : best[i];
                    which[i] = mine ? uint16_t(k) : which[i];
                }
                x += count;
            }
        }
    }
    return out;
}

Field settled(Field f, float lost) {
    settle(f, lost);
    return f;
}

// Shale

// Ridges with sharp backs, of several sizes: how stone looks where it has splintered.
Field splinters(int across, int down, int times, uint32_t seed) {
    Field out(BIG);
    float high = 1;
    for (int i = 0; i < times; i++) {
        const Field n = noise(across << i, down << i, 1, seed + uint32_t(i) * 7, BIG);
        for (size_t k = 0; k < out.at.size(); k++) out.at[k] -= std::abs(n.at[k]) * high;
        high /= 2;
    }
    balance(out);
    return out;
}

// A face of thin layers. Joints go down through several of them and break them into blocks, which stick out more or less. A block is
// made of thinner leaves that end one before the other.
Field shale() {
    Dice dice(7101);
    constexpr float HARD = 19;  // from this thickness on it is a bed of harder stone, which breaks into blocks
    std::vector<float> thick;
    float all = 0;
    while (all < BIG) {
        const float kind = dice.roll(), part = dice.roll();
        const float t = kind < 0.64f ? 3.5f + 4 * part : kind < 0.88f ? 8 + 6 * part : HARD + 14 * part;
        thick.push_back(t);
        all += t;
    }
    const int layers = int(thick.size());
    // Where each layer is broken.
    std::vector<std::vector<float>> breaks(thick.size());
    for (int i = 0; i < layers * 3 / 2; i++) {
        float x = dice.roll(0, BIG);
        const float way = 2.5f * dice.swing();
        const int first = int(dice.roll(0, float(layers))), many = 2 + int(dice.roll(0, 9));
        for (int k = 0; k < many; k++) {
            breaks[size_t((first + k) % layers)].push_back(x - BIG * std::floor(x / BIG));
            x += way + 5 * dice.swing();
        }
    }
    for (int k = 0; k < layers; k++)
        if (thick[size_t(k)] >= HARD)
            for (float x = dice.roll(0, 90); x < BIG; x += dice.roll(34, 130)) breaks[size_t(k)].push_back(x);
    // Zigzags that the edges and the faces of all blocks take their chips from. Now and then one breaks off at once.
    auto zigzag = [&](float least, float most) {
        std::vector<float> out(BIG);
        const float begin = dice.roll(-1, 1);
        float from = begin;
        for (int x = 0; x < BIG;) {
            const int wide = int(dice.roll(least, most)), end = std::min(x + wide, BIG);
            const float to = end == BIG ? begin : dice.roll(-1, 1), jump = dice.roll();
            for (int i = x; i < end; i++) out[size_t(i)] = mixed(from, to, float(i - x) / float(end - x));
            from = jump < 0.25f && end < BIG ? dice.roll(-1, 1) : to;
            x = end;
        }
        return out;
    };
    const std::vector<float> chips = zigzag(4, 26), faces = zigzag(9, 60);
    const Field dip = noise(2, 2, 2, 7121), bulge = noise(4, 7, 2, 7122);
    auto at = [](const Field& f, float x, float y) { return f.get(int(std::floor(x)) / 2, int(std::floor(y)) / 2); };
    Field high(BIG, -16), tone(BIG, 0.6f);
    float top = 0;
    for (int k = 0; k < layers; k++) {
        const float t = thick[size_t(k)] * BIG / all, far_out = dice.roll(), pale = 0.11f * dice.swing();
        const float out = dice.roll(-5, 5) + (far_out < 0.16f ? 6.0f : 0.0f);
        std::vector<float>& all_cuts = breaks[size_t(k)];
        if (all_cuts.empty()) all_cuts.push_back(dice.roll(0, BIG));
        std::sort(all_cuts.begin(), all_cuts.end());
        // Two of them that are very near leave a piece between them that looks like a knot in wood.
        const float least = 16 + 0.3f * t;
        std::vector<float> cuts;
        for (const float x : all_cuts)
            if (cuts.empty() || (x - cuts.back() > least && x < cuts[0] + BIG - least)) cuts.push_back(x);
        for (size_t i = 0; i < cuts.size(); i++) {
            const float x0 = cuts[i], x1 = i + 1 < cuts.size() ? cuts[i + 1] : cuts[0] + BIG, mid = (x0 + x1) / 2;
            const float mine = out + 5 * at(bulge, mid, top) + dice.roll(-5, 5), light = dice.swing(), swell = dice.roll(0.4f, 1.8f);
            const float leans = (at(dip, mid + 40, top) - at(dip, mid - 40, top)) * 6 / 80 + 0.01f * dice.swing();
            const float lean = leans * std::min(150 / (x1 - x0), 1.0f), off = 6 * at(dip, mid, top) + 0.7f * dice.swing();
            const float slant_left = 1.7f * dice.swing(), slant_right = 1.7f * dice.swing(), gone = dice.roll(), open = dice.roll();
            const bool hard = thick[size_t(k)] >= HARD;
            const float past = open < (hard ? 0.75f : 0.2f) ? -3 * open : 6, square = hard ? 0.3f : 1.0f;
            const int from_chip = int(dice.roll(0, BIG)), low_chip = int(dice.roll(0, BIG)), face = int(dice.roll(0, BIG));
            const float turn = 1.6f * dice.swing(), rough = dice.roll(0.8f, 4.2f);
            if (gone < 0.08f && t < 13 && x1 - x0 < 160) continue;  // it has fallen out
            // The leaves of the block: how far each one reaches to the left and to the right, and how far out.
            const int rows = int(t) + 8;
            std::vector<float> left(size_t(rows), 0.0f), right(size_t(rows), 0.0f), step(size_t(rows), 0.0f), shade(size_t(rows), 0.0f);
            for (int v = 0; v < rows;) {
                const int leaf = 2 + int(dice.roll(0, 5));
                const float a = dice.roll(), b = dice.roll(), s = dice.roll(-1, 1), p = dice.roll(-1, 1);
                for (int j = 0; j < leaf && v < rows; j++, v++)
                    left[size_t(v)] = 12 * a * a * a, right[size_t(v)] = 12 * b * b * b, step[size_t(v)] = s, shade[size_t(v)] = p;
            }
            const float reach = std::abs(lean) * (x1 - x0) / 2 + 3;
            const int y0 = int(std::floor(top + off - reach)), y1 = int(std::floor(top + off + t + reach));
            for (int y = y0; y <= y1; y++) {
                float *const h = high.row(high.inside(y)), *const c = tone.row(high.inside(y));
                for (int px = int(std::floor(x0 - 16)); px <= int(std::floor(x1 + 16)); px++) {
                    const float down = float(y) - top - off - lean * (float(px) - mid);
                    const float above = down - swell * chips[size_t((px + from_chip) & (BIG - 1))];
                    const float below = t + 1 - down - 0.8f * swell * chips[size_t((px + low_chip) & (BIG - 1))];
                    if (above < 0 || below < -5) continue;
                    const size_t leaf = size_t(clamp(int(down + 3), 0, rows - 1));
                    const float in_left = float(px) - x0 + past - square * left[leaf] - square * slant_left * (down - t / 2);
                    const float in_right = x1 + past - square * right[leaf] - square * slant_right * (down - t / 2) - float(px);
                    const float in = std::min(in_left, in_right);
                    if (in < -5) continue;
                    const float broken = rough * faces[size_t((px + face + int(turn * down)) & (BIG - 1))];
                    const float leaves = 1.5f * step[leaf] * held(0.6f + chips[size_t((px + 61 * int(leaf)) & (BIG - 1))]);
                    // It goes on behind its neighbors, so that no hole stays open between them.
                    const float behind = 1.4f * (std::max(-below, 0.0f) + std::max(-in, 0.0f));
                    const float now = mine + broken + leaves - 1.5f * held(1 - below / 2) - 1.2f * held(1 - in / 2) - behind;
                    float& was = h[high.inside(px)];
                    if (now <= was) continue;
                    was = now;
                    c[high.inside(px)] = 0.6f + pale + 0.1f * light + 0.07f * shade[leaf];
                }
            }
        }
        top += t;
    }
    // Cracks go straight down through a layer, and then a little to the side between it and the next one.
    Field cut(BIG);
    for (int i = 0; i < 34; i++) {
        Point here{double(dice.roll(0, BIG)), double(dice.roll(0, BIG))};
        const float lean = 0.5f * dice.swing();
        const int steps = 2 + int(dice.roll(0, 6));
        float wide = dice.roll(0.9f, 2.2f);
        for (int s = 0; s < steps; s++) {
            const float down = dice.roll(5, 17), aside = dice.roll(-7, 7), off = 0.25f * dice.swing();
            const Point low = plus(here, {double((lean + off) * down), double(down)}), next = plus(low, {double(aside), double(0.05f * aside)});
            line(cut, {here, wide, 1}, {low, wide * 0.7f, 0.8f});
            line(cut, {low, 1, 0.6f}, {next, 1, 0.6f});
            here = next;
            wide *= 0.92f;
        }
    }
    const Field grit = sum({{1, bumps(0.9, 0.9, 7111)}, {0.5f, bumps(4, 1.2, 7112)}, {0.6f, bumps(3, 2.4, 7113)}});
    calm(high, 0.14f);
    add(high, splinters(24, 46, 2, 7114), 1.15f);
    add(high, cut, -4.5f);
    add(high, grit, 0.3f);
    Field f = lit(high, {.steep = 0.6f, .drop = 0.8f, .soft = 3, .shadow = 0.85f, .glance = 0.62f, .rise = 2.2f, .top = 0.3f});
    for (size_t i = 0; i < f.at.size(); i++) f.at[i] *= tone.at[i] * (0.62f + 0.38f * held((high.at[i] + 14) / 14));
    return settled(std::move(f), 0.006f);
}

// Rock

// Small flat sides that meet in edges. The rows of them lean: from side to side it is `across` of them in one direction and `lean` in the
// other. These two have no common factor. `dx` and `dy` bend them by so many pixels.
Field facets(int across, int lean, const Field& dx, const Field& dy, float by, uint32_t seed) {
    // As many corners as there are cells. With the right step from one row to the next, all goes on over the sides.
    const int all = across * across + lean * lean;
    int step = 0;
    while ((across + all * lean - step * lean) % all != 0 || (lean + step * across) % all != 0) step++;
    auto corner = [&](int x, int y) { return sway(seed, uint32_t((x + step * y) % all), Luck::Height); };
    Field out(dx.side);
    const float cell = float(across) / float(out.side), slant = float(lean) / float(out.side);
    for (int y = 0; y < out.side; y++) {
        const float *const wx = dx.row(y), *const wy = dy.row(y);
        float* const to = out.row(y);
        int was_left = -1, was_top = -1;
        float high[4] = {};
        for (int x = 0; x < out.side; x++) {
            const float px = float(x) + by * wx[x], py = float(y) + by * wy[x];
            const float u = px * cell + py * slant + float(across), v = py * cell - px * slant + float(2 * across);
            const int left = int(u), top = int(v);
            if (left != was_left || top != was_top) {
                for (int i = 0; i < 4; i++) high[i] = corner(left + i % 2, top + i / 2);
                was_left = left, was_top = top;
            }
            const float a = u - float(left), b = v - float(top);
            if (a + b < 1) to[x] = high[0] + a * (high[1] - high[0]) + b * (high[2] - high[0]);
            else to[x] = high[3] + (1 - a) * (high[2] - high[3]) + (1 - b) * (high[1] - high[3]);
        }
    }
    return out;
}

// The face of a cliff. Big planes meet in sharp edges, and each one leans another way. Smaller pieces have broken off them.
Field cliff() {
    Dice dice(7224);
    std::vector<Piece> pieces = broken(5, BIG, 0, dice);
    for (Piece& p : pieces) p.lean_x = 0.28f * dice.swing(), p.lean_y = 0.28f * dice.swing(), p.high = 7 * dice.swing();
    // The stone breaks along a few directions, again and again. The two parts meet in an edge, or one of them has come off and is lower.
    for (int round = 0; round < 5; round++) {
        std::vector<Piece> finer;
        for (const Piece& p : pieces) {
            const float stays = dice.roll(), kind = dice.roll(), off = dice.swing();
            const float dx = dice.roll(-0.3f, 0.3f), dy = dice.roll(-0.3f, 0.3f), comes_off = dice.roll();
            const double big = std::sqrt(area_of(p));
            if (big < 22 || stays < 0.1f + 0.09f * float(round)) {
                finer.push_back(p);
                continue;
            }
            const Point way = heading(double((kind < 0.4f ? 0.29f : kind < 0.75f ? 0.06f : 0.4f) + 0.05f * off));
            const Point mid = middle_of(p), at = plus(mid, {double(dx) * big, double(dy) * big});
            const float there = p.high + p.lean_x * dx * float(big) + p.lean_y * dy * float(big);
            for (const Point w : {way, times(way, -1)}) {
                Piece half = half_of(p, at, w, 0);
                if (half.corners.size() < 3 || area_of(half) < 40) continue;
                const float bends = 0.3f * dice.swing() - 0.04f, step = dice.swing();
                const float nx = float(-w.y), ny = float(w.x);  // into this half
                half.lean_x = p.lean_x + bends * nx, half.lean_y = p.lean_y + bends * ny;
                const Point moved = minus(middle_of(half), at);
                half.high = there + half.lean_x * float(moved.x) + half.lean_y * float(moved.y);
                if (comes_off < 0.4f) half.high += 0.07f * float(big) * step;
                finer.push_back(std::move(half));
            }
        }
        pieces = std::move(finer);
    }
    const Field dx = spread(noise(5, 5, 5, 7202)), dy = spread(noise(5, 5, 5, 7203));
    const Broken b = laid_out(pieces, BIG, dx, dy, 4, 1.5f);
    const Field ridges = splinters(19, 19, 2, 7204), chips = facets(26, 9, dx, dy, 6, 7205), small_chips = facets(58, 19, dy, dx, 4, 7206);
    struct Plane { float x, y, high, lean_x, lean_y, rough, open; };
    std::vector<Plane> planes;
    for (const Piece& p : pieces) {
        const Point mid = middle_of(p);
        const float rough = dice.roll(0.3f, 1.5f), open = dice.roll();
        const float lean_x = clamp(p.lean_x, -0.6f, 0.6f), lean_y = clamp(p.lean_y, -0.6f, 0.6f);
        planes.push_back({float(mid.x), float(mid.y), p.high, lean_x, lean_y, rough, held(2.6f * open - 1.5f)});
    }
    const Field grit = sum({{1, bumps(1, 1, 7211)}, {0.9f, bumps(2.6, 2.6, 7212)}});
    Field rough = spread(grit), high(BIG), f(BIG);
    for (size_t i = 0; i < rough.at.size(); i++)
        rough.at[i] = 0.8f * ridges.at[i] + 4.2f * chips.at[i] + 1.9f * small_chips.at[i] + 0.3f * rough.at[i];
    // Of the plane at each place of a row: how it leans, how rough it is, and how dark the crack around it.
    std::vector<float> lean_x(BIG), lean_y(BIG), much(BIG), open(BIG);
    auto look_up = [&](int y) {
        const uint16_t* const which = b.which.data() + size_t(y) * BIG;
        for (size_t x = 0; x < BIG; x++) {
            const Plane& p = planes[which[x]];
            lean_x[x] = p.lean_x, lean_y[x] = p.lean_y, much[x] = p.rough, open[x] = p.open;
        }
    };
    for (int y = 0; y < BIG; y++) {
        look_up(y);
        const uint16_t* const which = b.which.data() + size_t(y) * BIG;
        float* const to = high.row(y);
        for (int x = 0; x < BIG; x++) {
            const Plane& p = planes[which[x]];
            // The nearest way there may lead over a side.
            float rx = float(x) - p.x, ry = float(y) - p.y;
            rx += rx < -WIDE ? BIG : rx >= WIDE ? -BIG : 0, ry += ry < -WIDE ? BIG : ry >= WIDE ? -BIG : 0;
            to[x] = p.high + p.lean_x * rx + p.lean_y * ry;
        }
        const float *const r = rough.row(y), *const m = much.data();
        for (int x = 0; x < BIG; x++) to[x] += m[x] * r[x];
    }
    // Each plane has a light of its own, up to its edges. So an edge is only as strong as the planes differ, or as one is in the shadow of
    // another.
    const Field dark = shadows(high, {.drop = 0.85f, .soft = 4});
    const Glance light(0.7f);
    std::vector<float> beside(BIG + 2);
    for (int y = 0; y < BIG; y++) {
        look_up(y);
        const float *const above = rough.row(rough.inside(y - 1)), *const below = rough.row(rough.inside(y + 1));
        const float *const deep = b.deep.row(y), *const d = dark.row(y);
        std::copy(rough.row(y), rough.row(y) + BIG, beside.begin() + 1);
        beside[0] = beside[BIG], beside[BIG + 1] = beside[1];
        const float *const r = beside.data(), *const lx = lean_x.data(), *const ly = lean_y.data(), *const m = much.data(), *const o = open.data();
        float* const to = f.row(y);
        for (int x = 0; x < BIG; x++) {
            const float sx = lx[x] + m[x] * 0.5f * (r[x + 2] - r[x]), sy = ly[x] + m[x] * 0.5f * (below[x] - above[x]);
            to[x] = light.on(sx, sy) * (1 - 0.6f * d[x]) * (1 - o[x] * held(1.6f - deep[x])) + 0.05f;
        }
    }
    return settled(std::move(f), 0.006f);
}

// Gravel

struct Pebble {
    float x, y, radius;
};
// Round spots that hardly touch, laid side by side: the big ones first, and smaller ones where there is still room. Each size is tried
// so many times.
struct Sizes {
    float most, least;
    int tries;
};
std::vector<Pebble> packed(std::initializer_list<Sizes> sizes, float overlap, int side, Dice& dice) {
    constexpr int CELLS = 32;  // the neighbors of a place are looked for in a few of these
    const float cell = float(side) / CELLS;
    std::vector<std::vector<Pebble>> in(CELLS * CELLS);
    std::vector<Pebble> out;
    auto near = [&](float off) { return off - float(side) * std::floor(off / float(side) + 0.5f); };
    float biggest = 0;
    for (const Sizes& s : sizes) {
        biggest = std::max(biggest, s.most);
        for (int i = 0; i < s.tries; i++) {
            const float x = dice.roll(0, float(side)), y = dice.roll(0, float(side)), radius = dice.roll(s.least, s.most);
            const int reach = int((radius + biggest) / cell) + 1, cx = int(x / cell), cy = int(y / cell);
            // It gets as big as there is room for.
            float room = radius;
            for (int j = -reach; j <= reach && room >= s.least; j++)
                for (int k = -reach; k <= reach && room >= s.least; k++)
                    for (const Pebble& p : in[size_t((cy + j) & (CELLS - 1)) * CELLS + size_t((cx + k) & (CELLS - 1))]) {
                        const float dx = near(p.x - x), dy = near(p.y - y);
                        room = std::min(room, far(dx, dy) - p.radius * overlap);
                    }
            if (room < s.least) continue;
            in[size_t(cy & (CELLS - 1)) * CELLS + size_t(cx & (CELLS - 1))].push_back({x, y, room});
            out.push_back({x, y, room});
        }
    }
    return out;
}

// Round and oval stones close together, big and small.
Field gravel() {
    Dice dice(7301);
    const std::vector<Pebble> stones = packed({{33, 24, 500}, {24, 15, 3000}, {15, 9, 9000}, {9, 5, 16000}}, 0.92f, BIG, dice);
    const Field specks = bumps(0.8, 0.8, 7314);
    Field high(BIG, -9), tone(BIG, 0.35f);
    for (const Pebble& p : stones) {
        const float flat = dice.roll(0.66f, 1), one = 0.1f * dice.swing(), two = 0.07f * dice.swing(), three = 0.05f * dice.swing();
        const float shade = 0.62f + 0.24f * dice.roll(-1, 1), thick = p.radius * 0.62f;
        const float lies = dice.roll(-3, 3) + 0.16f * p.radius, boxy = dice.roll(0, 0.5f);
        const float tilt_x = 0.16f * dice.swing(), tilt_y = 0.16f * dice.swing();
        const Point way = heading(0.5 * double(dice.roll()));
        const float wx = float(way.x), wy = float(way.y), long_ = p.radius * 1.14f / std::sqrt(flat), wide = long_ * flat;
        const float kind = dice.roll(), speckled = kind < 0.35f ? 0.05f : 0.012f, band = kind > 0.9f ? 0.22f : 0.0f;
        around(high, {p.x, p.y}, long_ * 1.2f, [&](float& v, float dx, float dy) {
            const float u = (dx * wx + dy * wy) / long_, w = (dy * wx - dx * wy) / wide, r = u * u + w * w;
            if (r > 1.5f) return;
            // Its outline is a little uneven: bumps go around it once, twice and three times.
            const float n = 1 / std::sqrt(r + 1e-6f), c = u * n, s = w * n, c2 = c * c - s * s, s2 = 2 * c * s;
            const float rim = 1 + one * c2 + two * s2 + three * (c2 * c - s2 * s) + 0.12f * boxy * (4 * c2 * s2 * c2 * s2 - 0.5f);
            const float in = 1 - r / (rim * rim);
            if (in <= 0) return;
            const float now = lies + thick * (std::sqrt(in) * (1 - 0.12f * in)) * 1.25f + tilt_x * dx + tilt_y * dy;
            if (now <= v) return;
            v = now;
            // Some stones are speckled, and some have bands.
            const size_t i = size_t(&v - high.at.data());
            const float speck = specks.at[(i / BIG * 131 + i * 3) & (specks.at.size() - 1)], from_band = std::abs(u * 0.8f + w - 0.3f + three * 6);
            tone.at[i] = shade + speckled * speck + band * held(1 - from_band * 9);
        });
    }
    const Field grit = sum({{1, bumps(0.9, 0.9, 7311)}, {0.8f, bumps(2.5, 2.5, 7312)}, {0.8f, bumps(7, 7, 7313)}});
    add(high, grit, 0.17f);
    Field f = lit(high, {.steep = 0.9f, .drop = 0.9f, .soft = 5, .shadow = 0.7f, .glance = 0.68f});
    for (size_t i = 0; i < f.at.size(); i++) f.at[i] *= tone.at[i] * (0.3f + 0.7f * held((high.at[i] + 9) / 12));
    return settled(std::move(f), 0.006f);
}

// Granite

// A flat crystal with straight sides, over what is there. Each of its sides is by chance so far from the middle. `inside` gets how far in a
// place is, and where it is along the crystal and across it, all in pixels. It says how bright that place is.
template <class F> void crystal(Field& f, Point at, float long_, float wide, float turns, Dice& dice, F inside) {
    constexpr int SIDES = 7;
    float a[SIDES], b[SIDES], c[SIDES];
    const Point way = heading(double(turns));
    const float wx = float(way.x), wy = float(way.y);
    for (int i = 0; i < SIDES; i++) {
        const float off = dice.roll(-0.045f, 0.045f), near = dice.roll(0.62f, 1);
        const Point n = heading(double(float(i) / SIDES + off));
        const float u = float(n.x), w = float(n.y);
        // The side of an oval, seen from the canvas.
        a[i] = u * wx - w * wy, b[i] = u * wy + w * wx, c[i] = near * far(u * long_, w * wide);
    }
    around(f, at, long_ + 1, [&](float& v, float dx, float dy) {
        float in = 1e9f;
        for (int i = 0; i < SIDES; i++) in = std::min(in, c[i] - a[i] * dx - b[i] * dy);
        if (in <= -0.5f) return;
        v = mixed(v, inside(in, dx * wx + dy * wy, dy * wx - dx * wy), held(in + 0.5f));
    });
}

// Polished granite: light and darker feldspar, gray glassy quartz, and black mica that lies in small heaps. All of them grew into each
// other, so any of them may cut off another one.
Field granite() {
    Dice dice(7401);
    const Field glass = noise(34, 34, 2, 7402, BIG), where = noise(12, 12, 2, 7403, BIG), fine = bumps(0.7, 0.7, 7404);
    // The oldest ones are seen where no other one lies over them.
    std::vector<Piece> oldest = broken(76, BIG, 0, dice);
    const Broken b = laid_out(oldest, BIG, glass, glass, 0.4f, 0.1f);
    std::vector<float> tones;
    for (size_t i = 0; i < oldest.size(); i++) {
        const float kind = dice.roll(), off = dice.swing();
        tones.push_back((kind < 0.4f ? 0.8f : kind < 0.65f ? 0.64f : 0.44f) + 0.09f * off);
    }
    Field f(BIG);
    for (size_t i = 0; i < f.at.size(); i++) f.at[i] = tones[b.which[i]] + 0.03f * glass.at[i] - 0.08f * held(1.2f - b.deep.at[i]);
    std::vector<float> streak(256);
    for (float& v : streak) v = dice.roll(-1, 1);
    auto feldspar = [&](Point at, float size, float middle) {
        const float flat = dice.roll(0.45f, 0.95f), turns = dice.roll(), tone = middle + 0.09f * dice.swing();
        const float slope = 0.09f * dice.swing() / size, lines = 0.05f * dice.roll();
        const int from = int(dice.roll(0, 256));
        crystal(f, at, size, size * flat, turns, dice, [&](float in, float along, float across) {
            const float line = streak[size_t((from + int(across * 1.4f + 400)) & 255)];
            return tone + slope * along + lines * line - 0.1f * held(1.2f - in);
        });
    };
    auto quartz = [&](Point at, float size) {
        const float flat = dice.roll(0.6f, 1), turns = dice.roll(), tone = 0.43f + 0.1f * dice.swing(), slope = 0.12f * dice.swing() / size;
        const int right = int(dice.roll(0, BIG)), down = int(dice.roll(0, BIG));
        crystal(f, at, size, size * flat, turns, dice, [&](float in, float along, float across) {
            return tone + slope * along + 0.04f * glass.get(int(along + 100) + right, int(across + 100) + down) - 0.05f * held(1.2f - in);
        });
    };
    auto mica = [&](Point at, float size) {
        const float flat = dice.roll(0.35f, 0.85f), turns = dice.roll(), stays = dice.roll(), tone = 0.1f + 0.07f * dice.swing(), shine = dice.roll();
        if (where.get(int(at.x), int(at.y)) < 2.6f * stays - 1.75f) return;
        const int from = int(dice.roll(0, 256));
        crystal(f, at, size, size * flat, turns, dice, [&](float, float, float across) {
            const float line = streak[size_t((from + int(across + 400)) & 255)];
            return tone + (shine > 0.75f ? 0.18f * held(line) : 0.03f * line);
        });
    };
    constexpr int ALL_OF_THEM = 11500;
    for (int i = 0; i < ALL_OF_THEM; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), kind = dice.roll(), part = dice.roll(), late = float(i) / ALL_OF_THEM;
        const Point at{x, y};
        const float size = mixed(12.5f, 4.2f, late) * (0.55f + 0.85f * part);
        if (kind < 0.32f) feldspar(at, size, 0.84f);
        else if (kind < 0.48f) feldspar(at, size, 0.66f);
        else if (kind < 0.67f) quartz(at, size);
        else mica(at, 0.45f * size + 0.8f);
    }
    add(f, fine, 0.012f);
    return settled(std::move(f), 0.004f);
}

// Marble

// Twice as big, and leaning: what goes across goes from the upper left down to the right then. It still goes on without a seam.
Field leaning(const Field& f, const Field& dx, const Field& dy, float by) {
    Field out(2 * f.side);
    for (int y = 0; y < out.side; y++)
        for (int x = 0; x < out.side; x++) {
            const float u = float(x) / 2 + by * dx.get(x, y), v = float(y + 2 * out.side - x) / 2 + by * dy.get(x, y);
            const float left = std::floor(u), top = std::floor(v);
            const int ix = int(left), iy = int(top);
            const float high = mixed(f.get(ix, iy), f.get(ix + 1, iy), u - left), low = mixed(f.get(ix, iy + 1), f.get(ix + 1, iy + 1), u - left);
            out.row(y)[x] = mixed(high, low, v - top);
        }
    return out;
}
// A vein flows on by chance in long curves. It begins and ends weak, and thinner ones part from it at a small angle. Its rim is crisp here
// and soft there.
void vein(Field& f, Dice& dice, Point at, float turns, float wide, float strength, float length, float begins, int parts) {
    const float straight = turns, whole = length;
    float swell = 1, bend = 0, soft = dice.roll(1.2f, 3);
    while (length > 0) {
        const float step = dice.roll(4, 9), left = std::max(length - step, 0.0f) / whole;
        const float way = turns + 0.022f * dice.swing(), more = dice.roll(0.3f, 1.7f), softer = dice.roll(1, 4.2f);
        const Point next = plus(at, times(heading(double(way)), double(step)));
        auto grown = [&](float rest) { return std::min(std::min(rest * 1.7f, 1.0f), begins + (1 - rest) * 6); };
        const float before = grown(length / whole), after = grown(left), then = mixed(swell, more, 0.25f);
        line(f, {at, wide * swell * (0.3f + 0.7f * before), strength * before}, {next, wide * then * (0.3f + 0.7f * after), strength * after}, soft);
        at = next;
        swell = then;
        soft = mixed(soft, softer, 0.12f);
        length -= step;
        bend = 0.92f * bend + 0.0032f * dice.swing();
        turns += bend + 0.008f * dice.swing() + 0.035f * (straight - turns);
        const float splits = dice.roll();
        if (parts == 0 || splits > 0.024f || length < 60) continue;
        const float side = dice.roll() < 0.5f ? -1.0f : 1.0f, off = side * dice.roll(0.03f, 0.1f);
        const float share = dice.roll(0.35f, 0.75f), reach = dice.roll(0.3f, 0.9f);
        vein(f, dice, at, turns + off, wide * share, strength * mixed(share, 1, 0.45f), length * reach, 1, parts - 1);
    }
}

// The same on a picture that is twice as big, moved by so many pixels of the small one.
Field enlarged(const Field& f, int right, int down) {
    Field out(2 * f.side);
    std::vector<float> mix(size_t(f.side), 0.0f);
    for (int y = 0; y < out.side; y++) {
        const float *const near = f.row(f.inside(y / 2 + down)), *const next = f.row(f.inside(y / 2 + down + (y % 2 ? 1 : -1)));
        for (int x = 0; x < f.side; x++) mix[size_t(x)] = 0.75f * near[x] + 0.25f * next[x];
        for (int x = 0; x < out.side; x++) {
            const int at = x / 2 + right, beside = at + (x % 2 ? 1 : -1);
            out.row(y)[x] = 0.75f * mix[size_t(f.inside(at))] + 0.25f * mix[size_t(f.inside(beside))];
        }
    }
    return out;
}

// Soft clouds, and thin veins in them that branch and fade. Next to a vein the stone is gray as well.
Field marble() {
    const Field dx = noise(9, 9, 2, 7501), dy = noise(9, 9, 2, 7502), fine = bumps(0.7, 0.7, 7507);
    const Field clouds = leaning(noise(2, 5, 4, 7525), dx, dy, 9);
    Dice dice(7520);
    Field veins(BIG);
    constexpr int GREAT = 7;
    for (int i = 0; i < GREAT; i++) {
        const float x = (float(i) + 0.6f * dice.roll()) / GREAT * BIG, y = float(i * 3 % GREAT) / GREAT * BIG, turns = 0.12f + 0.03f * dice.swing();
        const float wide = dice.roll(1.7f, 3.8f), strength = dice.roll(0.5f, 0.95f), length = dice.roll(600, 1100);
        vein(veins, dice, {x, y}, turns, wide, strength, length, 0, 3);
    }
    for (int i = 0; i < 26; i++) {
        const float x = dice.roll(0, BIG), y = dice.roll(0, BIG), other = dice.roll(), turns = (other < 0.75f ? 0.12f : 0.33f) + 0.05f * dice.swing();
        const float wide = dice.roll(0.7f, 1.4f), strength = dice.roll(0.25f, 0.6f), length = dice.roll(140, 480);
        vein(veins, dice, {x, y}, turns, wide, strength, length, 0, 2);
    }
    veins = bent(veins, spread(dx), spread(dy), 5);
    // The gray beside them, made on a smaller picture.
    Field beside(WIDE);
    for (int y = 0; y < WIDE; y++)
        for (int x = 0; x < WIDE; x++) beside.row(y)[x] = veins.get(2 * x, 2 * y) + veins.get(2 * x + 1, 2 * y + 1);
    Field near = beside;
    soften(near, 2.2, 2.2);
    soften(beside, 14, 14);
    // It lies more to one side of the vein than to the other.
    const Field close = enlarged(near, 1, -1), gray = enlarged(beside, 7, -7);
    Field f = clouds;
    for (size_t i = 0; i < f.at.size(); i++) {
        const float dark = 0.34f * veins.at[i] + 0.45f * gray.at[i] * (1 - 0.35f * clouds.at[i]) + 0.22f * close.at[i];
        // The brightest cloud stays near the others, and where veins meet it gets no black spot. One would see these come again.
        f.at[i] = 0.042f * f.at[i] / (1 + 0.25f * std::abs(f.at[i])) - dark / (1 + 0.8f * dark);
    }
    add(f, fine, 0.004f);
    return settled(std::move(f), 0.004f);
}

// Dry mud

// Mud that has dried breaks into plates. The first cracks are wide, and later ones go from one of them straight to another. The rim of a
// plate dries first and curls up.
Field cracked_earth() {
    Dice dice(7601);
    std::vector<Piece> plates = broken(5, BIG, 4.2f, dice);
    for (int round = 0; round < 4; round++) {
        std::vector<Piece> finer;
        for (const Piece& p : plates) {
            const float stays = dice.roll(), wide = dice.roll(0.75f, 1.25f);
            const double big = std::sqrt(area_of(p));
            if (big < 38 || (round > 0 && stays < 0.16f * float(round))) {
                finer.push_back(p);
                continue;
            }
            // Of a few cracks the one that leaves the roundest plates.
            const Point mid = middle_of(p);
            Point at, way;
            double best = -1;
            for (int i = 0; i < 7; i++) {
                const float turn = dice.roll(0, 0.5f), dx = dice.roll(-0.2f, 0.2f), dy = dice.roll(-0.2f, 0.2f);
                const Point w = heading(double(turn)), q = plus(mid, {double(dx) * big, double(dy) * big});
                const double good = std::min(round_as(half_of(p, q, w, 0)), round_as(half_of(p, q, times(w, -1), 0)));
                if (good > best) best = good, at = q, way = w;
            }
            const float gap = wide * (round == 0 ? 3 : round == 1 ? 2.1f : 1.4f);
            for (const Point w : {way, times(way, -1)}) {
                Piece half = half_of(p, at, w, gap);
                if (half.corners.size() >= 3 && area_of(half) > 60) finer.push_back(std::move(half));
            }
        }
        plates = std::move(finer);
    }
    const Field dx = spread(noise(6, 6, 5, 7602)), dy = spread(noise(6, 6, 5, 7603)), where = noise(7, 7, 2, 7604, BIG);
    const Broken b = laid_out(plates, BIG, dx, dy, 3.4f, 7), fresh = laid_out(broken(13, BIG, 0, dice), BIG, dy, dx, 3.4f, 1);
    struct Plate { float x, y, lean_x, lean_y, high, tone, curl; };
    std::vector<Plate> all;
    for (const Piece& p : plates) {
        const Point mid = middle_of(p);
        const float a = 0.05f * dice.swing(), d = 0.05f * dice.swing(), high = 1.6f * dice.swing(), tone = 0.05f * dice.swing();
        const float curl = dice.roll(2, 5.5f);
        all.push_back({float(mid.x), float(mid.y), a, d, high, tone, curl});
    }
    const Field grit = sum({{1, bumps(0.9, 0.9, 7611)}, {0.8f, bumps(2.4, 2.4, 7612)}, {0.7f, bumps(6, 6, 7613)}});
    Field high(BIG), tone(BIG);
    for (int y = 0; y < BIG; y++) {
        float *const h = high.row(y), *const t = tone.row(y);
        const float* const small = grit.row(grit.inside(y));
        for (int x = 0; x < BIG; x++) {
            const size_t i = size_t(y) * BIG + size_t(x);
            const Plate& p = all[b.which[i]];
            float rx = float(x) - p.x, ry = float(y) - p.y;
            rx -= BIG * std::floor(rx / BIG + 0.5f), ry -= BIG * std::floor(ry / BIG + 0.5f);
            // Cracks are wider here and narrower there, and a few that have only begun are as thin as a hair.
            const float in = b.deep.at[i] + 0.7f * std::min(where.at[i], 0.7f), rim = held(1 - in / 17), on = eased(-1.6f, 0.9f, in);
            const float hair = held(1.5f - fresh.deep.at[i]) * eased(0.1f, 1.1f, where.at[i]);
            const float bump = (0.09f + 0.07f * held(0.5f * dy.at[i])) * small[x & (WIDE - 1)] + 0.6f * dx.at[i] - 1.6f * hair;
            const float plate = p.high + p.lean_x * rx + p.lean_y * ry + p.curl * rim * rim + bump;
            h[x] = mixed(-11 + 0.4f * dy.at[i], plate, on);
            t[x] = mixed(0.25f, 0.6f + p.tone + 0.12f * rim * rim * rim - 0.2f * hair + 0.012f * small[(x + 211) & (WIDE - 1)], on);
        }
    }
    Field f = lit(high, {.steep = 0.95f, .drop = 0.9f, .soft = 5, .shadow = 0.6f, .glance = 0.62f});
    for (size_t i = 0; i < f.at.size(); i++) f.at[i] *= tone.at[i];
    return settled(std::move(f), 0.005f);
}

// A wall of stones that were laid without mortar

// Rows of stones, big and small ones. A stone is as wide as high or wider, so a long piece is cut across, and a high one along.
Field stone_wall() {
    Dice dice(7701);
    std::vector<Piece> stones;
    constexpr int ROWS = 7;
    constexpr float GAP = 2;
    float highs[ROWS + 1] = {}, all = 0;
    for (int i = 1; i <= ROWS; i++) {
        all += dice.roll(0.75f, 1.35f);
        highs[i] = all;
    }
    for (int i = 0; i < ROWS; i++) {
        const double top = double(highs[i] / all * BIG), low = double(highs[i + 1] / all * BIG), first = double(dice.roll(0, BIG));
        // Each stone leans a little against the next one.
        const int count = 4 + int(dice.roll(0, 2));
        std::vector<Point> joints;
        for (int k = 0; k < count; k++) {
            const float off = dice.roll(-0.2f, 0.2f), lean = 9 * dice.swing();
            joints.push_back({first + (k + double(off)) * BIG / count, double(lean)});
        }
        for (int k = 0; k < count; k++) {
            const Point a = joints[size_t(k)];
            Point b = joints[size_t((k + 1) % count)];
            if (k + 1 == count) b.x += BIG;
            stones.push_back({{{a.x + a.y, top}, {b.x + b.y, top}, {b.x - b.y, low}, {a.x - a.y, low}}, {GAP, GAP, GAP, GAP}});
        }
    }
    for (int round = 0; round < 4; round++) {
        std::vector<Piece> finer;
        for (const Piece& p : stones) {
            double left = 1e9, right = -1e9, top = 1e9, low = -1e9;
            for (const Point& c : p.corners) {
                left = std::min(left, c.x), right = std::max(right, c.x);
                top = std::min(top, c.y), low = std::max(low, c.y);
            }
            const float stays = dice.roll(), aside = dice.roll(-0.22f, 0.22f), off = dice.swing(), wanted = dice.roll(0.9f, 1.7f);
            const double wide = right - left, high = low - top;
            if ((wide < 44 && high < 44) || (round > 0 && stays < 0.3f && wide < 2.4 * high) || area_of(p) < 1500) {
                finer.push_back(p);
                continue;
            }
            const bool across = wide > double(wanted) * high;
            const Point way = heading((across ? 0.25 : 0) + 0.016 * double(off));
            const Point at = plus(middle_of(p), {across ? double(aside) * wide : 0, across ? 0 : double(aside) * high});
            for (const Point w : {way, times(way, -1)}) finer.push_back(half_of(p, at, w, GAP));
        }
        stones = std::move(finer);
    }
    const Field dx = spread(noise(6, 6, 4, 7702)), dy = sum({{1, spread(noise(6, 6, 4, 7703))}, {1.7f, noise(5, 5, 1, 7706, BIG)}});
    const Broken b = laid_out(stones, BIG, dx, dy, 2.6f, 11);
    struct Stone { float x, y, lean_x, lean_y, high, tone, rough, round; };
    std::vector<Stone> looks;
    for (const Piece& p : stones) {
        const Point mid = middle_of(p);
        const float u = 0.07f * dice.swing(), v = 0.07f * dice.swing(), high = 2.5f * dice.swing(), tone = 0.6f + 0.15f * dice.roll(-1, 1);
        const float rough = dice.roll(0.5f, 1.4f), round = dice.roll(7, 15);
        looks.push_back({float(mid.x), float(mid.y), u, v, high, tone, rough, round});
    }
    const Field chips = facets(38, 13, dx, dy, 6, 7704), ridges = splinters(26, 26, 2, 7705);
    const Field grit = sum({{1, bumps(1, 1, 7711)}, {0.8f, bumps(2.6, 2.6, 7712)}});
    Field high(BIG), tone(BIG);
    for (int y = 0; y < BIG; y++) {
        float *const h = high.row(y), *const t = tone.row(y);
        const float* const small = grit.row(grit.inside(y));
        for (int x = 0; x < BIG; x++) {
            const size_t i = size_t(y) * BIG + size_t(x);
            const Stone& s = looks[b.which[i]];
            float rx = float(x) - s.x, ry = float(y) - s.y;
            rx += rx < -WIDE ? BIG : rx >= WIDE ? -BIG : 0, ry += ry < -WIDE ? BIG : ry >= WIDE ? -BIG : 0;
            const float in = b.deep.at[i], rim = held(1 - in / s.round), on = eased(-1.8f, 0.8f, in);
            const float bump = s.rough * (2.6f * chips.at[i] + 0.7f * ridges.at[i] + 0.3f * small[x & (WIDE - 1)]);
            h[x] = mixed(-12, s.high + s.lean_x * rx + s.lean_y * ry - 0.42f * s.round * rim * rim + bump, on);
            t[x] = mixed(0.2f, s.tone + 0.012f * small[(x + 211) & (WIDE - 1)], on);
        }
    }
    Field f = lit(high, {.steep = 0.9f, .drop = 0.9f, .soft = 5, .shadow = 0.6f, .glance = 0.66f});
    for (size_t i = 0; i < f.at.size(); i++) f.at[i] *= tone.at[i];
    return settled(std::move(f), 0.005f);
}

}  // namespace

std::span<const Maker> stone_grains() {
    static constexpr Maker all[] = {
        {{"grain-shale", "Shale"}, shale, BIG},
        {{"grain-cliff", "Cliff"}, cliff, BIG},
        {{"grain-gravel", "Gravel"}, gravel, BIG},
        {{"grain-granite", "Granite"}, granite, BIG},
        {{"grain-marble", "Marble"}, marble, BIG},
        {{"grain-cracked-earth", "Cracked earth"}, cracked_earth, BIG},
        {{"grain-stone-wall", "Stone wall"}, stone_wall, BIG},
    };
    return all;
}

}  // namespace paint::formulas
