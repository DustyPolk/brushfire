// Filling a place that is closed off by lines, also if there are small gaps in them.
//
// The paint only runs through places that are wider than a gap, as if a round spot was pushed around in there. The
// corners that the spot is too wide for are filled after that with smaller and smaller ones, but only if they do not
// lead to another wide place: that would be a gap. In the end the paint goes on under the lines, so that nothing shines
// through at their edges.
#include <algorithm>
#include <array>
#include <cmath>

#include "paint/bits.hpp"
#include "paint/drawing.hpp"
#include "paint/numbers.hpp"
#include "paint/pixels.hpp"

namespace paint {

namespace {

constexpr int SPOT = 8;                // the radius of the spot that has to fit through: gaps up to twice as wide are closed
constexpr uint32_t ALIKE = 32;         // colors that differ by this much in any channel can still be one place
constexpr uint32_t SAME = 1;           // the same if the place has the color of the paint already: a second click would take lines away
constexpr int UNDER = 3, THROUGH = 6;  // pixels that paint goes under a line, and how many more under a thin one
constexpr int64_t EDGE = 40;           // empty pixels around all paint that are enough to know that a place is open
constexpr int64_t MOST_TILES = 1024, FIRST = 16;  // tiles to search at most, and along each side to begin with
constexpr size_t WORDS = SIDE / 64;               // of a row of a tile

using Ends = std::array<bool, 4>;  // left, upper, right, lower

// A part of the canvas in whole tiles, from the first one up to but not including the second.
struct Plot { int64_t x0, y0, x1, y1; };
Plot plot_of(Area a) { return {a.x0 >> 8, a.y0 >> 8, (a.x1 + 255) >> 8, (a.y1 + 255) >> 8}; }

// What is unlike the place to fill.
struct Walls {
    Bits all;
    Bits below;  // the part of it that is on the layers below the marked one: paint would hide it
};

// What the clicked pixel holds.
struct Clicked {
    uint32_t own;    // on the marked layer
    uint32_t seen;   // on all layers together, on paper
    uint32_t under;  // on the layers below the marked one, on paper
    uint32_t alike;  // how much other colors may differ from these
};

// Marks the pixels of a tile that do not look like `ground` on paper. The tile is the one at a column and row.
void mark_unlike(Bits& b, const uint32_t* pixels, size_t col, size_t row, uint32_t ground, uint32_t alike) {
    // Most pixels are like the one before them.
    uint32_t last = 0;
    bool unlike = apart(on_paper(0), ground) > alike;
    for (size_t y = 0; y < SIDE; y++)
        for (size_t w = 0; w < WORDS; w++) {
            const uint32_t* px = pixels + y * SIDE + w * 64;
            uint64_t word = 0;
            for (size_t i = 0; i < 64; i++) {
                if (px[i] != last) {
                    last = px[i];
                    unlike = apart(on_paper(last), ground) > alike;
                }
                word |= uint64_t(unlike) << i;
            }
            b.words[(row * SIDE + y) * b.wide + col * WORDS + w] = word;
        }
}

// Takes away the marks where the marked layer has a line of its own.
void clear_own(Bits& b, const Sheet& s, Key key, size_t col, size_t row, uint32_t own, uint32_t alike) {
    const Tile* t = s.tile(0, key);
    if (!t) return;
    for (size_t y = 0; y < SIDE; y++)
        for (size_t w = 0; w < WORDS; w++) {
            uint64_t& word = b.words[(row * SIDE + y) * b.wide + col * WORDS + w];
            if (!word) continue;
            for (size_t i = 0; i < 64; i++)
                if (apart(t->pixels[y * SIDE + w * 64 + i], own) > alike) word &= ~(uint64_t(1) << i);
        }
}

// Marks what is not in the selected area, whose edge closes a place off like a line.
void mark_beside(Bits& b, const Stencil::Part& p, size_t col, size_t row) {
    if (p.much == Stencil::Much::All) return;
    for (size_t y = 0; y < SIDE; y++)
        for (size_t w = 0; w < WORDS; w++) {
            uint64_t word = p.much == Stencil::Much::None ? ~uint64_t(0) : 0;
            if (word == 0)
                for (size_t i = 0; i < 64; i++) word |= uint64_t(p.pixels[y * SIDE + w * 64 + i] >> 24 >= 128) << i;
            b.words[(row * SIDE + y) * b.wide + col * WORDS + w] |= word;
        }
}

Walls walls_of(const Drawing& d, Plot on, Clicked c) {
    const size_t cols = size_t(on.x1 - on.x0), rows = size_t(on.y1 - on.y0);
    Walls out{Bits::blank(cols * WORDS, rows * SIDE), Bits::blank(cols * WORDS, rows * SIDE)};
    // What is below shows through a layer that multiplies, and does not show at all through solid paint.
    const bool hides = d.at() > 0 && d.layer().mix == Mix::Normal && c.own >> 24 < 255;
    Pixels sum(AREA);
    for (size_t row = 0; row < rows; row++)
        for (size_t col = 0; col < cols; col++) {
            const Key key{int32_t(on.x0 + int64_t(col)), int32_t(on.y0 + int64_t(row))};
            auto put_together = [&](size_t n) {
                if (!pile(d.layers(), n, [&](size_t i) { return d.layers()[i].sheet.tile(0, key); }, sum.data())) std::fill(sum.begin(), sum.end(), 0);
            };
            if (hides) {
                put_together(d.at());
                mark_unlike(out.below, sum.data(), col, row, c.under, c.alike);
                clear_own(out.below, d.layer().sheet, key, col, row, c.own, c.alike);
            }
            put_together(d.layers().size());
            mark_unlike(out.all, sum.data(), col, row, c.seen, c.alike);
            if (d.area()) mark_beside(out.all, d.area()->part(0, key), col, row);
        }
    return out;
}

// Whether a round spot of radius `r` fits in there. Past the sides all is free.
bool fits(const Bits& walls, int64_t x, int64_t y, int r) {
    const int64_t wide = int64_t(walls.wide * 64), high = int64_t(walls.high);
    for (int dy = -r; dy <= r; dy++) {
        if (y + dy < 0 || y + dy >= high) continue;
        const int half = half_width(r, std::abs(dy));
        for (int dx = -half; dx <= half; dx++)
            if (x + dx >= 0 && x + dx < wide && walls.has(size_t(x + dx), size_t(y + dy))) return false;
    }
    return true;
}

// The widest spot that fits over a pixel, up to `SPOT`, and where its middle is then.
struct Room { int r; size_t x, y; };
Room room(const Bits& walls, size_t x, size_t y) {
    for (int r = SPOT; r > 0; r--) {
        int least = INT32_MAX;
        Room best{};
        for (int dy = -r; dy <= r; dy++) {
            const int half = half_width(r, std::abs(dy));
            for (int dx = -half; dx <= half; dx++) {
                const int64_t mx = int64_t(x) + dx, my = int64_t(y) + dy;
                if (mx < 0 || my < 0 || mx >= int64_t(walls.wide * 64) || my >= int64_t(walls.high)) continue;
                if (dx * dx + dy * dy < least && fits(walls, mx, my, r)) {
                    least = dx * dx + dy * dy;
                    best = {r, size_t(mx), size_t(my)};
                }
            }
        }
        if (best.r) return best;
    }
    return {0, x, y};
}

Bits only(const Bits& like, size_t x, size_t y) {
    Bits out = Bits::blank(like.wide, like.high);
    out.set(x, y);
    return out;
}

// All that is covered by a round spot of radius `r` that stays clear of the walls.
Bits swept(const Bits& walls, int r) { return (~walls.grown(r)).grown(r); }

// What a spot covers that is pushed around as far as it gets, from where its middle is at (x, y).
Bits pushed(const Bits& walls, Room at) { return only(walls, at.x, at.y).flooded(~walls.grown(at.r)).grown(at.r); }

// The first pixel that is in `goal` on the way from a pixel through `way`.
std::optional<std::array<size_t, 2>> nearest(const Bits& way, const Bits& goal, size_t x, size_t y) {
    Bits seen = only(way, x, y);
    std::vector<std::array<size_t, 2>> next;  // all that are one step farther away
    for (std::vector<std::array<size_t, 2>> edge = {{x, y}}; !edge.empty(); edge.swap(next), next.clear())
        for (const auto [px, py] : edge) {
            if (goal.has(px, py)) return {{px, py}};
            auto go = [&](bool there, size_t qx, size_t qy) {
                if (!there || seen.has(qx, qy) || !way.has(qx, qy)) return;
                seen.set(qx, qy);
                next.push_back({qx, qy});
            };
            go(px > 0, px - 1, py);
            go(px + 1 < way.wide * 64, px + 1, py);
            go(py > 0, px, py - 1);
            go(py + 1 < way.high, px, py + 1);
        }
    return {};
}

// The place around a pixel, and past which sides it could go on. `painted` tells that there is paint and not only paper.
struct Found { Bits place; Ends sides; };
Found find_place(const Bits& walls, size_t x, size_t y, bool painted) {
    const Bits open = ~walls;
    const Room here = room(walls, x, y);
    if (painted && here.r < SPOT) {
        // A narrow thing that is painted, like a line, has no gaps. It is only thinner here and there.
        Bits place = only(walls, x, y).flooded(open);
        const Ends sides = place.sides(2);
        return {std::move(place), sides};
    }
    Bits place = pushed(walls, here), others = swept(walls, SPOT);
    std::optional<Bits> corner;
    int least = here.r;
    if (here.r < SPOT)
        if (auto at = nearest(place, others, x, y)) {
            // It is only a corner of a wide place.
            corner = std::move(place);
            Room wide = room(walls, (*at)[0], (*at)[1]);
            wide.r = SPOT;
            place = pushed(walls, wide);
            least = SPOT;
        }
    others = others.without(place);
    Bits reach = place.flooded(open.without(others));
    const Ends sides = reach.sides(2 * SPOT + 2);
    if (sides != Ends{}) return {std::move(reach), sides};
    bool narrow = least < SPOT;
    while (least > 0) {
        int k = narrow ? (least + 1) / 2 : least / 2;
        if (narrow && k == least) k = 0;
        least = k;
        // The rest of the place, as far as a smaller spot gets.
        const Bits more = place.flooded(place | swept(walls, k).without(others)).without(place);
        // What leads to another place is a gap.
        place |= more.without(others.flooded(others | more));
        // A strand can get half as wide and still go on, but it does not go on into the next one.
        if (narrow) {
            others |= swept(walls, here.r).without(place);
            narrow = false;
        }
    }
    // Whatever is around it, the pixel that was clicked is meant.
    if (corner) place |= only(walls, x, y).flooded(corner->without(others));
    return {std::move(place), sides};
}

// Goes on from what is filled under the lines around it, and tells which lines are thin. From the other places the same
// is done, so that paint does not come out on the other side of a line, and two colors meet in its middle.
struct Lines { Bits out, thin; };
Lines under_lines(const Bits& place, const Walls& walls) {
    // Holes in a rough line are no places.
    Bits others = (~walls.all.grown(1)).grown(1).without(place);
    const Bits lines = ~(place | others);
    Bits thin = lines.without((~(~lines).grown(THROUGH)).grown(THROUGH));
    const Bits free = lines.without(walls.below), through = free & thin;
    Bits out = place;
    for (int i = 0; i < UNDER + THROUGH; i++) {
        out |= (out.grown(1) & (i < UNDER ? free : through)).without(others);
        others |= (others.grown(1) & lines).without(out);
    }
    return {std::move(out), std::move(thin)};
}

// A color of which there is only as much as `a` says.
uint32_t thinned(uint32_t p, uint32_t a) {
    uint32_t out = 0;
    for (int s : {0, 8, 16, 24}) out |= (((p >> s) & 255) * a + 127) / 255 << s;
    return out;
}

using Parts = std::array<double, 4>;
Parts off_from(uint32_t p, uint32_t ground) {
    Parts out;
    for (int i = 0; i < 4; i++) out[size_t(i)] = double((p >> (i * 8)) & 255) - double((ground >> (i * 8)) & 255);
    return out;
}
double times_each(const Parts& a, const Parts& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; }

// How much of a pixel at the edge of a line is the line, and not the ground around it. That is told by the pixel close by
// that is most of all a line.
template <class F> double share_of_line(F&& pixel, int64_t x, int64_t y, uint32_t ground) {
    Parts far{};
    double most = 0;
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++) {
            const Parts off = off_from(pixel(x + dx, y + dy), ground);
            const double sum = times_each(off, off);
            if (sum > most) {
                most = sum;
                far = off;
            }
        }
    if (most == 0) return 0;
    return clamp(times_each(off_from(pixel(x, y), ground), far) / most, 0.0, 1.0);
}

// A pixel in which `part` of the ground is another one.
uint32_t with_ground(uint32_t p, uint32_t was, uint32_t now, double part) {
    const Parts off = off_from(now, was);
    const double a = std::round(clamp(double(p >> 24) + off[3] * part, 0.0, 255.0));
    uint32_t out = uint32_t(a) << 24;
    for (int i = 0; i < 3; i++) {
        const double c = double((p >> (i * 8)) & 255) + off[size_t(i)] * part;
        out |= uint32_t(std::round(clamp(c, 0.0, a))) << (i * 8);
    }
    return out;
}

// What to put where.
struct Pour {
    Plot on;
    Bits all;
    Walls walls;
    Bits rim;        // the edge of a line that is below, which only takes on as much as is not line
    Bits thin;       // lines that paint goes all the way through under
    uint32_t paint;  // or 0 to clear
    Clicked was;
    bool keeps;      // the layer is locked
};

// What a pixel becomes that held `p`.
uint32_t poured(const Drawing& d, const Pour& f, size_t bx, size_t by, uint32_t p) {
    const uint32_t paint = f.keeps ? thinned(f.paint, p >> 24) : f.paint, own = f.was.own;
    if (!f.walls.all.has(bx, by)) return paint;
    const int64_t x = f.on.x0 * SIDE + int64_t(bx), y = f.on.y0 * SIDE + int64_t(by);
    if (f.rim.has(bx, by)) return with_ground(p, p, paint, 1 - double(apart(on_paper(d.pixel(x, y)), f.was.seen)) / 255);
    const bool thin = f.thin.has(bx, by);
    if (!thin && apart(p, own) <= f.was.alike) {
        // The line is on another layer. Under the middle of a thick one, paint would only be seen if it is see-through.
        auto seen = [&](int64_t i, int64_t j) { return on_paper(d.pixel(i, j)); };
        return share_of_line(seen, x, y, f.was.seen) < 0.9 ? paint : p;
    }
    uint32_t out = p;
    if (own != 0 || !thin) {
        const uint32_t now = f.keeps ? thinned(f.paint, own >> 24) : f.paint;
        auto on_layer = [&](int64_t i, int64_t j) { return d.layer().sheet.pixel(i, j); };
        out = with_ground(p, own, now, 1 - share_of_line(on_layer, x, y, own));
    }
    // Where there was next to nothing around a thin line, the paint goes behind it.
    if (thin && own >> 24 <= ALIKE && !f.keeps && f.paint != 0) out = over(f.paint, out, 1, false);
    return out;
}

// A pixel that takes on another color, as far as nothing holds it off.
uint32_t held_off(uint32_t was, uint32_t now, uint32_t beside) {
    uint32_t out = 0;
    for (int s : {0, 8, 16, 24}) out |= (((was >> s) & 255) * beside + ((now >> s) & 255) * (255 - beside) + 127) / 255 << s;
    return out;
}

// Fills a tile. None if that changes nothing.
std::optional<Old> poured_tile(const Drawing& d, const Pour& f, size_t col, size_t row) {
    const Stencil::Part* const within = d.area() ? &d.area()->part(0, {int32_t(f.on.x0 + int64_t(col)), int32_t(f.on.y0 + int64_t(row))}) : nullptr;
    if (within && within->much == Stencil::Much::None) return {};
    const uint32_t* const beside = within && within->much == Stencil::Much::Some ? within->pixels.data() : nullptr;
    Old tile;
    bool other = false;
    for (size_t y = 0; y < SIDE; y++)
        for (size_t w = 0; w < WORDS; w++) {
            const size_t at = (row * SIDE + y) * f.all.wide + col * WORDS + w;
            const uint64_t word = f.all.words[at];
            if (!word) continue;
            if (tile.pixels.empty()) {
                tile = d.layer().sheet.copy_of({int32_t(f.on.x0 + int64_t(col)), int32_t(f.on.y0 + int64_t(row))});
                if (tile.pixels.empty()) tile.pixels.resize(AREA);
            }
            uint32_t* px = &tile.pixels[y * SIDE + w * 64];
            const bool plain = !f.keeps && f.walls.all.words[at] == 0;
            for (size_t i = 0; i < 64; i++) {
                if (!(word >> i & 1)) continue;
                uint32_t now = plain ? f.paint : poured(d, f, col * SIDE + w * 64 + i, row * SIDE + y, px[i]);
                if (beside) now = held_off(px[i], now, beside[y * SIDE + w * 64 + i] >> 24);
                other |= now != px[i];
                px[i] = now;
            }
        }
    if (!other) return {};
    if (is_blank(tile.pixels)) tile.pixels.clear();
    return tile;
}

// Whether the pixels at all these places of the plot have the color already.
bool is_all(const Sheet& sheet, const Plot& on, const Bits& places, uint32_t color) {
    for (int64_t ty = on.y0; ty < on.y1; ty++)
        for (int64_t tx = on.x0; tx < on.x1; tx++) {
            const Tile* t = sheet.tile(0, {int32_t(tx), int32_t(ty)});
            for (size_t y = 0; y < size_t(SIDE); y++)
                for (size_t x = 0; x < size_t(SIDE); x++) {
                    if (!places.has(size_t(tx - on.x0) * SIDE + x, size_t(ty - on.y0) * SIDE + y)) continue;
                    if (!t || apart(t->pixels[y * SIDE + x], color) > SAME) return false;
                }
        }
    return true;
}

}  // namespace

Filled Drawing::fill(int64_t x, int64_t y, std::optional<uint32_t> color, Area sight) {
    settle();
    if (area_ && !area_->has(x, y)) return Filled::Beside;
    const uint32_t own = layer().sheet.pixel(x, y);
    if (!color && own == 0) return Filled::Same;
    const auto end = area_ ? area_->bounds() : std::nullopt;
    const auto b = end ? end : bounds();
    if (!b) return Filled::Open;
    const Plot whole = plot_of({b->x0 - EDGE, b->y0 - EDGE, b->x1 + EDGE, b->y1 + EDGE});
    const int64_t tx = x >> 8, ty = y >> 8;
    if (tx < whole.x0 || ty < whole.y0 || tx >= whole.x1 || ty >= whole.y1) return Filled::Open;
    const bool again = color && own == (0xff000000u | *color);
    const Clicked clicked{own, on_paper(pixel(x, y)), on_paper(pixel_of(at_, x, y)), again ? SAME : ALIKE};
    const Plot s = plot_of(sight);
    Plot on{std::min(tx, std::max({s.x0, whole.x0, tx - FIRST / 2})), std::min(ty, std::max({s.y0, whole.y0, ty - FIRST / 2})),
            std::max(tx + 1, std::min({s.x1, whole.x1, tx + FIRST / 2})), std::max(ty + 1, std::min({s.y1, whole.y1, ty + FIRST / 2}))};
    for (;;) {
        const int64_t cols = on.x1 - on.x0, rows = on.y1 - on.y0;
        if (cols * rows > MOST_TILES) return Filled::Vast;
        Walls walls = walls_of(*this, on, clicked);
        const Found f = find_place(walls.all, size_t(x - on.x0 * SIDE), size_t(y - on.y0 * SIDE), own >> 24 > ALIKE);
        if (f.sides != Ends{}) {
            // It may go on past what was looked at.
            const Ends last = {on.x0 == whole.x0, on.y0 == whole.y0, on.x1 == whole.x1, on.y1 == whole.y1};
            for (size_t i = 0; i < 4; i++)
                if (f.sides[i] && last[i]) return Filled::Open;
            if (f.sides[0]) on.x0 = std::max(on.x0 - cols, whole.x0);
            if (f.sides[1]) on.y0 = std::max(on.y0 - rows, whole.y0);
            if (f.sides[2]) on.x1 = std::min(on.x1 + cols, whole.x1);
            if (f.sides[3]) on.y1 = std::min(on.y1 + rows, whole.y1);
            continue;
        }
        // Beside a line it is as full as it gets.
        if (again && is_all(layer().sheet, on, f.place.without(walls.all.grown(UNDER)), own)) return Filled::Same;
        Bits rim = (f.place.grown(1) & walls.below & walls.all).without(f.place);
        Lines lines = under_lines(f.place, walls);
        const Pour pour{on, std::move(lines.out) | rim, std::move(walls), std::move(rim), std::move(lines.thin),
                        color ? 0xff000000u | *color : 0, clicked, layer().locked};
        // The edges of lines are told by the pixels around them, so all is made before any of it is put in place.
        std::vector<Old> tiles;
        for (size_t row = 0; row < size_t(rows); row++)
            for (size_t col = 0; col < size_t(cols); col++)
                if (auto tile = poured_tile(*this, pour, col, row)) tiles.push_back(std::move(*tile));
        if (tiles.empty()) return Filled::Same;
        for (Old& t : tiles) t.pixels = layers_[at_].sheet.exchange(t.key, std::move(t.pixels));
        add_tiles(std::move(tiles));
        return Filled::Done;
    }
}

}  // namespace paint
