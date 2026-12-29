#include "paint/stencil.hpp"

#include <algorithm>
#include <cmath>

#include "paint/lift.hpp"
#include "paint/numbers.hpp"

namespace paint {

namespace {

using Much = Stencil::Much;
constexpr int THIN = 4;  // rows to a row of pixels: up and down an edge has so many steps, and across it is exact

Much opposite(Much m) { return m == Much::All ? Much::None : m == Much::None ? Much::All : m; }

// How much of each pixel of a tile is inside of a line, from 0 to 1. `to` is only written if that is some of it. `small` is
// how many pixels a place of the canvas is.
Much covered(std::span<const Point> around, double small, Key key, std::vector<float>& to) {
    const Point corner{double(key.x) * SIDE, double(key.y) * SIDE};
    auto at = [&](size_t i) { return minus(times(around[i == around.size() ? 0 : i], small), corner); };
    struct Edge { Point up, low; int way; };
    auto cross = [](const Edge& e, double y) { return e.up.x + (e.low.x - e.up.x) * (y - e.up.y) / (e.low.y - e.up.y); };
    std::vector<Edge> edges;  // the ones that are on the rows of the tile, in it or to the left of it
    bool on = false;
    for (size_t i = 0; i < around.size(); i++) {
        const Point p = at(i), q = at(i + 1);
        const Edge e = p.y < q.y ? Edge{p, q, 1} : Edge{q, p, -1};
        if (e.low.y <= 0 || e.up.y >= SIDE || std::min(p.x, q.x) >= SIDE) continue;
        // A long one can go by far from here, though both of its ends are beyond the tile.
        const double x0 = e.up.y < 0 ? cross(e, 0) : e.up.x, x1 = e.low.y > SIDE ? cross(e, SIDE) : e.low.x;
        if (std::min(x0, x1) >= SIDE) continue;
        edges.push_back(e);
        on |= std::max(x0, x1) > 0;
    }
    if (!on) {
        // The line does not come here, so all of the tile is what its middle is.
        int turns = 0;
        for (const Edge& e : edges)
            if (e.up.y <= SIDE / 2 && e.low.y > SIDE / 2) turns += e.way;
        return turns != 0 ? Much::All : Much::None;
    }
    struct Crossing { int row; float x; int way; };
    std::vector<Crossing> all;
    for (const Edge& e : edges) {
        const int from = int(std::max(std::ceil(e.up.y * THIN - 0.5), 0.0)), end = int(std::min(std::ceil(e.low.y * THIN - 0.5), double(SIDE * THIN)));
        for (int row = from; row < end; row++) all.push_back({row, float(clamp(cross(e, (row + 0.5) / THIN), 0.0, double(SIDE))), e.way});
    }
    std::sort(all.begin(), all.end(), [](const Crossing& a, const Crossing& b) { return a.row != b.row ? a.row < b.row : a.x < b.x; });
    to.assign(AREA, 0);
    constexpr float ONE = 1.0f / THIN;
    int turns = 0;
    for (size_t i = 0; i < all.size(); i++) {
        const Crossing& a = all[i];
        if (i == 0 || all[i - 1].row != a.row) turns = 0;
        turns += a.way;
        if (turns == 0) continue;
        // On the right side of the tile nothing is known of the lines, so there it goes on to the end.
        const float end = i + 1 < all.size() && all[i + 1].row == a.row ? all[i + 1].x : float(SIDE);
        const int x0 = std::min(int(a.x), SIDE - 1), x1 = std::min(int(end), SIDE - 1);
        float* const row = to.data() + a.row / THIN * SIDE;
        if (x0 == x1) {
            row[x0] += (end - a.x) * ONE;
            continue;
        }
        row[x0] += (float(x0 + 1) - a.x) * ONE;
        for (int x = x0 + 1; x < x1; x++) row[x] += ONE;
        row[x1] += (end - float(x1)) * ONE;
    }
    return Much::Some;
}

}  // namespace

void Stencil::join(std::vector<Point> around, Joins how) {
    if (how == Joins::New) turns_.clear();
    turns_.push_back({how == Joins::Take ? Turn::Take : Turn::Add, std::move(around)});
    parts_.clear();
}

void Stencil::invert() {
    turns_.push_back({Turn::Invert});
    parts_.clear();
}

const Stencil::Part& Stencil::part(int level, Key key) const {
    if (auto it = parts_.find({level, key}); it != parts_.end()) return it->second;
    return parts_.emplace(Site{level, key}, made(level, key)).first->second;
}

// How much of a tile is inside. `in` says it for each pixel if that is some.
Much Stencil::gathered(int level, Key key, std::vector<float>& in) const {
    const double small = 1 / double(uint64_t(1) << level);
    Much much = Much::None;
    std::vector<float> one;
    for (const Turn& t : turns_) {
        if (t.what == Turn::Invert) {
            if (much == Much::Some) for (float& f : in) f = 1 - f;
            much = opposite(much);
            continue;
        }
        const bool adds = t.what == Turn::Add;
        const Much other = covered(t.around, small, key, one);
        if (other == Much::None || much == (adds ? Much::All : Much::None)) continue;
        if (other == Much::All) much = adds ? Much::All : Much::None;
        else if (much != Much::Some) {
            in = one;
            if (!adds) for (float& f : in) f = 1 - f;
            much = Much::Some;
        } else
            for (size_t i = 0; i < in.size(); i++) in[i] = adds ? std::max(in[i], one[i]) : std::min(in[i], 1 - one[i]);
    }
    return much;
}

Stencil::Part Stencil::made(int level, Key key) const {
    std::vector<float> in;
    if (const Much much = gathered(level, key, in); much != Much::Some) return {much, {}};
    Part out{Much::Some, Pixels(AREA)};
    uint32_t least = 255, most = 0;
    for (size_t i = 0; i < in.size(); i++) {
        const uint32_t beside = 255 - uint32_t(clamp(in[i], 0.0f, 1.0f) * 255 + 0.5f);
        least = std::min(least, beside);
        most = std::max(most, beside);
        out.pixels[i] = beside << 24;
    }
    if (most == 0) return {Much::All, {}};
    if (least == 255) return {Much::None, {}};
    return out;
}

bool Stencil::has(int64_t x, int64_t y) const {
    const Part& p = part(0, {int32_t(x >> 8), int32_t(y >> 8)});
    return p.much == Much::All || (p.much == Much::Some && p.pixels[size_t((y & 255) * SIDE + (x & 255))] >> 24 < 128);
}

std::optional<Area> Stencil::bounds() const {
    std::optional<Area> all;
    for (const Turn& t : turns_) {
        if (t.what == Turn::Invert) return {};
        if (t.what != Turn::Add || t.around.empty()) continue;
        const auto [x0, x1] = std::minmax_element(t.around.begin(), t.around.end(), [](Point a, Point b) { return a.x < b.x; });
        const auto [y0, y1] = std::minmax_element(t.around.begin(), t.around.end(), [](Point a, Point b) { return a.y < b.y; });
        auto whole = [](double x) { return whole_number<int64_t>(x); };
        const Area one{whole(std::floor(x0->x)), whole(std::floor(y0->y)), whole(std::ceil(x1->x)), whole(std::ceil(y1->y))};
        all = all ? all->with(one) : one;
    }
    return all.value_or(Area{});
}

bool Stencil::is_empty() const {
    const auto b = bounds();
    if (!b) return false;
    int level = 0;
    while (std::max(b->x1 - b->x0, b->y1 - b->y0) >> level > 4 * SIDE) level++;
    for (int64_t y = b->y0 >> level >> 8; y <= b->y1 >> level >> 8; y++)
        for (int64_t x = b->x0 >> level >> 8; x <= b->x1 >> level >> 8; x++)
            if (is_anything(level, {int32_t(x), int32_t(y)})) return false;
    return true;
}

// From far away, all or nothing is sure. Where there is a line, something thin may be left or it may only look like that, so
// there it looks closer.
bool Stencil::is_anything(int level, Key key) const {
    std::vector<float> in;
    const Much much = gathered(level, key, in);
    if (much != Much::Some) return much == Much::All;
    if (level == 0) return made(level, key).much != Much::None;
    for (int i = 0; i < 4; i++)
        if (is_anything(level - 1, {key.x * 2 + (i & 1), key.y * 2 + (i >> 1)})) return true;
    return false;
}

Bits Stencil::marks(Area box) const {
    Bits out = Bits::blank(size_t(box.x1 - box.x0 + 63) / 64, size_t(box.y1 - box.y0));
    for (const Turn& t : turns_) {
        if (t.what == Turn::Invert) out = ~out;
        else if (t.what == Turn::Add) out |= inside(t.around, box);
        else out = out.without(inside(t.around, box));
    }
    return out;
}

}  // namespace paint
