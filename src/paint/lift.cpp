#include "paint/lift.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

#include "paint/layer.hpp"
#include "paint/eight.hpp"
#include "paint/numbers.hpp"

namespace paint {

namespace {

constexpr double ROUGH = 1'500'000;     // pieces with more pixels are drawn roughly while the hand pulls at them
constexpr double LEAST = 1.0 / 1024.0;  // steps along a row are rounded, so they stay this far from the outer pixels

// The same at half its width, or at half its height.
Piece halved(const Piece& p, bool across) {
    Piece out = across ? Piece::blank((p.w + 1) / 2, p.h) : Piece::blank(p.w, (p.h + 1) / 2);
    const size_t row = p.w + 2, next = across ? 1 : row;
    constexpr uint32_t PAIR = 0x00ff00ff, HALF = 0x00010001;
    for (size_t y = 0; y < out.h; y++) {
        const uint32_t* from = &p.pixels[(across ? y + 1 : y * 2 + 1) * row + 1];
        uint32_t* to = &out.pixels[(y + 1) * (out.w + 2) + 1];
        for (size_t x = 0; x < out.w; x++) {
            const uint32_t *at = from + (across ? x * 2 : x), a = at[0], b = at[next];
            const uint32_t rb = (a & PAIR) + (b & PAIR) + HALF, ga = (a >> 8 & PAIR) + (b >> 8 & PAIR) + HALF;
            to[x] = (rb >> 1 & PAIR) | (ga >> 1 & PAIR) << 8;
        }
    }
    return out;
}

// How often something can be halved until it is less than twice as long as it should be.
size_t halvings(size_t size, double goal) {
    size_t n = 0;
    for (; size > 1 && goal * 2 <= double(size); size = (size + 1) / 2) n++;
    return n;
}

// The channels of a pixel with room above each.
uint64_t spread_out(uint32_t p) { return (uint64_t(p) & 0xff00ff00) << 24 | (p & 0x00ff00ff); }
uint32_t packed(uint64_t x) { return uint32_t((x & 0x00ff00ff) | (x >> 24 & 0xff00ff00)); }
// A mean of two of these, with `f` of 256 of the second one.
uint64_t mean(uint64_t a, uint64_t b, uint64_t f) {
    return (a * (256 - f) + b * f + 0x0080008000800080) >> 8 & 0x00ff00ff00ff00ff;
}

// Four pixels at once. Of each there is a pair in 64 bits, and `Shares` are how much of 256 both count.
struct Shares {
    U16 each;  // for two channels of the first one, and then of the second one
    explicit Shares(U64 second) {
        second |= second << 16;
        each = U16((0x01000100 - second) | second << 32);
    }
};
// The same mean as above of two channels of each pair, in the lower half of the 64 bits.
U64 mean(U64 pair, Shares by) {
    const U64 parts = U64(U16(pair) * by.each);
    return (parts + (parts >> 32) + 0x00800080) >> 8 & 0x00ff00ff;
}

constexpr int64_t ONE = 1 << 20;  // the side of a pixel in the numbers that these count in
int64_t in_ones(double x) { return int64_t(std::round(x * double(ONE))); }

// Draws a row of pixels that lie on a slanting line through a piece. It begins at (u, v), and must not get out.
void draw_row(uint32_t* to, size_t n, const uint32_t* from, size_t row, int64_t u, int64_t v, int64_t du, int64_t dv, bool rough) {
    if (du == ONE && dv == 0 && u % ONE == 0 && v % ONE == 0) {
        // The pixels are where they were, or some whole ones further.
        std::memcpy(to, from + size_t(v >> 20) * row + size_t(u >> 20), n * sizeof *to);
        return;
    }
    if (rough) {
        u += ONE / 2;
        v += ONE / 2;
        for (size_t i = 0; i < n; i++, u += du, v += dv) to[i] = from[size_t(v >> 20) * row + size_t(u >> 20)];
        return;
    }
    size_t i = 0;
    const uint64_t u0 = uint64_t(u), v0 = uint64_t(v), step = uint64_t(du), fall = uint64_t(dv);
    U64 us{u0, u0 + step, u0 + step * 2, u0 + step * 3}, vs{v0, v0 + fall, v0 + fall * 2, v0 + fall * 3};
    for (; i + 4 <= n; i += 4, u += du * 4, v += dv * 4, us += step * 4, vs += fall * 4) {
        // The two pixels at each place, and the two below them.
        auto pair = [&](int64_t k, size_t below) {
            uint64_t two;
            std::memcpy(&two, from + (size_t((v + dv * k) >> 20) + below) * row + size_t((u + du * k) >> 20), sizeof two);
            return two;
        };
        const U64 high{pair(0, 0), pair(1, 0), pair(2, 0), pair(3, 0)}, low{pair(0, 1), pair(1, 1), pair(2, 1), pair(3, 1)};
        // Many pixels are like the ones around them.
        if (const U8 h = U8(high), l = U8(low), one = all(h[0]); is_zero((h ^ one) | (l ^ one))) {
            std::memcpy(to + i, &one, 4 * sizeof *to);
            continue;
        }
        const Shares across(us >> 12 & 255), down(vs >> 12 & 255);
        auto both = [&](int shift) {
            constexpr uint64_t EVERY_OTHER = 0x00ff00ff00ff00ff;
            return mean(mean(high >> shift & EVERY_OTHER, across) | mean(low >> shift & EVERY_OTHER, across) << 32, down);
        };
        const U8 out = U8(both(0) | both(8) << 8);
        const auto four = __builtin_shufflevector(out, out, 0, 2, 4, 6);
        std::memcpy(to + i, &four, sizeof four);
    }
    for (; i < n; i++, u += du, v += dv) {
        const uint32_t* at = from + size_t(v >> 20) * row + size_t(u >> 20);
        const uint32_t a = at[0], b = at[1], c = at[row], d = at[row + 1];
        const uint64_t fx = uint64_t(u >> 12) & 255, fy = uint64_t(v >> 12) & 255;
        to[i] = packed(mean(mean(spread_out(a), spread_out(b), fx), mean(spread_out(c), spread_out(d), fx), fy));
    }
}

std::vector<Key> keys_of(Area a) {
    std::vector<Key> out;
    for (int64_t y = a.y0 >> 8; y <= (a.y1 - 1) >> 8; y++)
        for (int64_t x = a.x0 >> 8; x <= (a.x1 - 1) >> 8; x++) out.push_back({int32_t(x), int32_t(y)});
    return out;
}

// What a tile holds without the piece that was taken from there.
Pixels without_piece(const Sheet& s, Key key, const Piece& p, Area home) {
    const Tile* t = s.tile(0, key);
    if (!t) return {};
    const int64_t ox = int64_t(key.x) * SIDE, oy = int64_t(key.y) * SIDE;
    const size_t x0 = size_t(std::max(home.x0 - ox, int64_t(0))), x1 = size_t(std::min(home.x1 - ox, int64_t(SIDE)));
    // Calls f(row of the tile, row of the piece at x0, or nullptr if the piece is not on that row) until it says no.
    auto each_row = [&](auto f) {
        for (int64_t y = 0; y < SIDE; y++) {
            const bool on = y + oy >= home.y0 && y + oy < home.y1;
            if (!f(size_t(y) * SIDE, on ? &p.pixels[size_t(y + oy - home.y0 + 1) * (p.w + 2) + size_t(int64_t(x0) + ox - home.x0) + 1] : nullptr)) return false;
        }
        return true;
    };
    // Often all of it was taken. Then there is no need for a copy.
    if (each_row([&](size_t at, const uint32_t* taken) {
            const uint32_t* row = &t->pixels[at];
            if (!taken) return is_blank({row, SIDE});
            uint32_t left = 0;
            for (size_t x = x0; x < x1; x++) left |= taken[x - x0] ? 0 : row[x];
            return left == 0 && is_blank({row, x0}) && is_blank({row + x1, SIDE - x1});
        })) return {};
    Pixels px = t->pixels;
    each_row([&](size_t at, const uint32_t* taken) {
        for (size_t x = x0; taken && x < x1; x++) px[at + x] = taken[x - x0] ? 0 : px[at + x];
        return true;
    });
    return px;
}

}  // namespace

Bits inside(std::span<const Point> places, Area box) {
    const size_t w = size_t(box.x1 - box.x0), h = size_t(box.y1 - box.y0);
    Bits out = Bits::blank((w + 63) / 64, h);
    // Where the line crosses the middle of each row, and whether it goes down or up there.
    struct Crossing { double x; int way; };
    std::vector<std::vector<Crossing>> rows(h);
    const double top = double(box.y0) + 0.5;
    for (size_t i = 0; i < places.size(); i++) {
        const Point p = places[i], q = places[i + 1 == places.size() ? 0 : i + 1];
        const bool falls = p.y < q.y;
        const Point up = falls ? p : q, low = falls ? q : p;
        for (double y = std::max(std::ceil(up.y - top), 0.0); y < double(h) && y + top < low.y; y++) {
            const double t = (y + top - up.y) / (low.y - up.y);
            rows[size_t(y)].push_back({up.x + (low.x - up.x) * t, falls ? 1 : -1});
        }
    }
    for (size_t y = 0; y < h; y++) {
        auto& row = rows[y];
        std::stable_sort(row.begin(), row.end(), [](Crossing a, Crossing b) { return a.x < b.x; });
        int turns = 0;
        for (size_t i = 0; i + 1 < row.size(); i++) {
            turns += row[i].way;
            if (turns == 0) continue;
            auto column = [&](double x) { return size_t(clamp(std::ceil(x - double(box.x0) - 0.5), 0.0, double(w))); };
            out.set_run(column(row[i].x), column(row[i + 1].x), y);
        }
    }
    return out;
}

bool draw_piece(const Piece& p, size_t across, size_t down, size_t w, size_t h, const Pose& pose, bool rough, Key key, uint32_t* to) {
    const double c = std::cos(pose.turn), s = std::sin(pose.turn);
    const double kx = double(w) / (2 * pose.w) / double(uint64_t(1) << across), ky = double(h) / (2 * pose.h) / double(uint64_t(1) << down);
    const double du = c * kx, dv = -s * ky;
    const double left = double(key.x) * 256 + 0.5 - pose.mid.x, top = double(key.y) * 256 + 0.5 - pose.mid.y;
    const double most_u = double(p.w + 1), most_v = double(p.h + 1);
    bool any = false;
    for (int y = 0; y < SIDE; y++) {
        // The place in the piece at the left end of the row. A half more takes in the empty pixels beside it.
        const double dy = top + y;
        const double u = (left * c + dy * s + pose.w) * kx + 0.5, v = (dy * c - left * s + pose.h) * ky + 0.5;
        int x0 = 0, x1 = SIDE;
        auto cut = [&](double at, double step, double most) {
            if (std::abs(step) < 1e-12) {
                if (at < 0 || at >= most) x1 = x0;
                return;
            }
            const double a = -at / step, b = (most - at) / step;
            x0 = std::max(x0, int(clamp(std::ceil(std::min(a, b)), 0.0, 256.0)));
            x1 = std::min(x1, int(clamp(std::ceil(std::max(a, b)), 0.0, 256.0)));
        };
        cut(u, du, most_u);
        cut(v, dv, most_v);
        auto is_in = [&](int x) {
            const double a = u + du * x, b = v + dv * x;
            return a >= LEAST && a <= most_u - LEAST && b >= LEAST && b <= most_v - LEAST;
        };
        while (x0 < x1 && !is_in(x0)) x0++;
        while (x0 < x1 && !is_in(x1 - 1)) x1--;
        uint32_t* const line = to + y * SIDE;
        if (x0 >= x1) x0 = x1 = SIDE;
        std::fill(line, line + x0, 0u);
        std::fill(line + x1, line + SIDE, 0u);
        if (x0 >= x1) continue;
        any = true;
        draw_row(line + x0, size_t(x1 - x0), p.pixels.data(), p.w + 2, in_ones(u + du * x0), in_ones(v + dv * x0),
                 in_ones(du), in_ones(dv), rough);
    }
    return any;
}

std::optional<Lifted> Lifted::from(const Sheet& s, Area a, const Bits* marked) {
    Piece all = Piece::blank(size_t(a.x1 - a.x0), size_t(a.y1 - a.y0));
    // The first and the last column and row with something in them.
    size_t x0 = all.w, y0 = all.h, x1 = 0, y1 = 0;
    for (Key key : keys_of(a)) {
        const Tile* t = s.tile(0, key);
        if (!t) continue;
        const int64_t ox = int64_t(key.x) * SIDE, oy = int64_t(key.y) * SIDE;
        for (int64_t y = std::max(a.y0, oy); y < std::min(a.y1, oy + SIDE); y++)
            for (int64_t x = std::max(a.x0, ox); x < std::min(a.x1, ox + SIDE); x++) {
                const uint32_t c = t->pixels[size_t((y - oy) * SIDE + x - ox)];
                if (c == 0) continue;
                const size_t px = size_t(x - a.x0), py = size_t(y - a.y0);
                if (marked && !marked->has(px, py)) continue;
                all.at(px, py) = c;
                x0 = std::min(x0, px);
                x1 = std::max(x1, px + 1);
                y0 = std::min(y0, py);
                y1 = std::max(y1, py + 1);
            }
    }
    if (x1 == 0) return {};
    const Area home{a.x0 + int64_t(x0), a.y0 + int64_t(y0), a.x0 + int64_t(x1), a.y0 + int64_t(y1)};
    if (home != a) {
        Piece tight = Piece::blank(x1 - x0, y1 - y0);
        for (size_t y = 0; y < tight.h; y++) std::copy_n(&all.at(x0, y0 + y), tight.w, &tight.at(0, y));
        all = std::move(tight);
    }
    const double w = double(all.w) / 2, h = double(all.h) / 2;
    const Pose first{{double(home.x0) + w, double(home.y0) + h}, w, h};
    return Lifted{std::move(all), home, first, {first}};
}

void Lifted::show(Sheet& sheet, bool there) {
    const Pose pose = poses.now;
    const size_t w = piece.w, h = piece.h;
    const size_t across = halvings(w, pose.w * 2), down = halvings(h, pose.h * 2);
    if (across + down == 0) small.reset();
    else if (!small || small->across != across || small->down != down) {
        Piece p = halved(piece, across > 0);
        for (size_t i = 1; i < across + down; i++) p = halved(p, i < across);
        small = Small{across, down, std::move(p)};
    }
    const Piece& drawn_from = small ? small->piece : piece;
    const bool roughly = poses.held && pose.w * pose.h * 4 > ROUGH;
    const bool begins = before.empty();
    std::set<Key> all(on.begin(), on.end());
    if (begins)
        for (Key k : keys_of(home)) {
            all.insert(k);
            rest[k] = without_piece(sheet, k, piece, home);
        }
    if (there) {
        const Area box = pose.bounds();
        for (Key k : keys_of({box.x0 - 1, box.y0 - 1, box.x1 + 1, box.y1 + 1})) all.insert(k);
    }
    std::vector<Key> now_on;
    // What a tile held can hold the next one.
    Pixels top, px;
    for (Key key : all) {
        top.resize(AREA);
        if (!there) std::fill(top.begin(), top.end(), 0u);
        const bool drawn = there && draw_piece(drawn_from, across, down, w, h, pose, roughly, key, top.data());
        const auto without = rest.find(key);
        if (!drawn && !(begins && without != rest.end()) && std::find(on.begin(), on.end(), key) == on.end()) continue;
        const auto was = before.find(key);
        const Tile* t = sheet.tile(0, key);
        const Pixels none, &under = without != rest.end() ? without->second : was != before.end() ? was->second : t ? t->pixels : none;
        if (drawn) now_on.push_back(key);
        if (under.empty()) std::swap(px, top);
        else {
            px = under;
            if (drawn) lay(px.data(), top.data(), 1, Mix::Normal);
        }
        Pixels gone = is_blank(px) ? sheet.exchange(key, {}) : sheet.exchange(key, std::exchange(px, {}));
        if (was == before.end()) before.emplace(key, std::move(gone));
        else if (px.empty()) px = std::move(gone);
    }
    on = std::move(now_on);
    stale = false;
    rough = roughly;
}

}  // namespace paint
