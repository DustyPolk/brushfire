#include "paint/smear.hpp"

#include <cmath>

#include "paint/eight.hpp"
#include "paint/numbers.hpp"
#include "paint/pixels.hpp"
#include "paint/sample.hpp"

namespace paint {

namespace {
constexpr int64_t ROOM = 8;    // beside each row that is carried, for blocks of eight that are only partly on it
constexpr int64_t APART = 2;   // the places whose mean a pixel gets are about so far from each other, see `Around`
constexpr int64_t ASIDE = 16;  // and there are at most so many of them on each side
}

void refine(float* fine, const Pixels& from, const Blocks& on) {
    on.each_run([&](int y, int x0, int x1) { for (int x = x0; x < x1; x += 8) {
        const int at = y * SIDE + x;
        U8 p = from.empty() ? all(0u) : load(from.data() + at);
        for (int i = 0; i < 4; i++) store(fine + at + i * AREA, channel8(p, i * 8));
    } });
}

void coarsen(uint32_t* to, const float* fine, const Pixels& before, const Blocks& on, bool keeps, const uint32_t* beside) {
    if (keeps && before.empty()) return;
    on.each_run([&](int y, int x0, int x1) { for (int x = x0; x < x1; x += 8) {
        const int at = y * SIDE + x;
        F8 r = load(fine + at), g = load(fine + at + AREA), b = load(fine + at + 2 * AREA), a = load(fine + at + 3 * AREA);
        if (keeps) {
            // Where nothing is left that could tell the color, it stays as it was.
            const U8 old = load(before.data() + at);
            const F8 was = channel8(old, 24), k = was / most(a, all(1.0e-6f));
            auto kept = [&](F8 now, int s) { return a > 1.0e-6f ? now * k : channel8(old, s); };
            r = kept(r, 0), g = kept(g, 8), b = kept(b, 16), a = was;
        }
        if (beside) {
            const U8 old = before.empty() ? all(0u) : load(before.data() + at);
            const F8 k = 1.0f - channel8(load(beside + at), 24) * (1.0f / 255.0f);
            auto held = [&](F8 now, int s) { const F8 was = channel8(old, s); return was + (now - was) * k; };
            r = held(r, 0), g = held(g, 8), b = held(b, 16), a = held(a, 24);
        }
        store(to + at, whole8(r, g, b, a));
    } });
}

Finger finger_of(const Tip& tip) {
    Finger f;
    // Even, so that its middle is between pixels, and with room for the edge of a tiny tip.
    f.side = 2 * int64_t(std::ceil(tip.extent)) + 2;
    const size_t side = size_t(f.side);
    f.tip.assign(side * side, 0);
    f.from.assign(side, 0);
    f.to.assign(side, 0);
    f.carried.assign(4 * side * side, 0);
    const float middle = float(f.side / 2), outer = tip.extent + 0.75f;
    for (size_t y = 0; y < side; y++) {
        const float uy = float(y) + 0.5f - middle, room = outer * outer - uy * uy;
        if (room <= 0) continue;
        const float half = std::sqrt(room);
        f.from[y] = std::max(int(std::floor(middle - half)), 0);
        f.to[y] = std::min(int(std::ceil(middle + half)), int(f.side));
        for (int x = f.from[y]; x < f.to[y]; x++) {
            const float ux = float(x) + 0.5f - middle;
            float much = 0;
            if (!tip.tiny) much = falloff(tip, std::sqrt(ux * ux + uy * uy));
            else
                for (int j = 0; j < 4; j++)
                    for (int i = 0; i < 4; i++) {
                        const float sx = ux + (float(i) * 0.25f - 0.375f), sy = uy + (float(j) * 0.25f - 0.375f);
                        much += falloff(tip, std::sqrt(sx * sx + sy * sy)) * (1.0f / 16.0f);
                    }
            f.tip[y * side + size_t(x)] = much;
        }
    }
    return f;
}

namespace {

// One channel of one pixel, or of eight.
template <class F> inline void drag(F& pixel, F& carried, F tip, float strength, bool first) {
    const F was = pixel;
    if (first) carried = was;
    else {
        pixel = was + (carried - was) * (tip * strength);
        const F next = carried * strength + was * (1.0f - strength);
        // It would never get to 0, but to numbers so small that they take the processor many times as long.
        carried = next > 1.0e-20f ? next : F{};
    }
}

// The rows y0 to y1 of the canvas, as far as the dab is on them.
void rub(Finger& finger, const Rub& r, int64_t y0, int64_t y1) {
    const int64_t side = finger.side, plane = side * side, cx = r.x - r.ox;
    y0 = std::max({y0, r.oy + r.on.y0, r.y});
    y1 = std::min({y1, r.oy + r.on.y1, r.y + side});
    for (int64_t y = y0; y < y1; y++) {
        const size_t j = size_t(y - r.y);
        int x = int(std::max<int64_t>(r.on.x0, cx + finger.from[j]));
        const int end = int(std::min<int64_t>(r.on.x1, cx + finger.to[j]));
        float* const row = r.fine + (y - r.oy) * SIDE;
        // The first pixel there, on the tip and in what is carried.
        const float* const tip = finger.tip.data() + int64_t(j) * side;
        float* const carried = finger.carried.data() + int64_t(j) * side;
        for (; x + 8 <= end; x += 8) {
            const F8 much = load(tip + (x - cx));
            for (int i = 0; i < 4; i++) {
                F8 f = load(row + x + i * AREA), c = load(carried + (x - cx) + i * plane);
                drag(f, c, much, r.strength, r.first);
                store(row + x + i * AREA, f);
                store(carried + (x - cx) + i * plane, c);
            }
        }
        for (; x < end; x++)
            for (int i = 0; i < 4; i++) drag(row[x + i * AREA], carried[(x - cx) + i * plane], tip[x - cx], r.strength, r.first);
    }
}

}  // namespace

// A wide dab is on more memory than the processor keeps at hand. So all dabs do a few rows before any does the next ones.
// That comes to the same as long as they go only down or only up: what a dab needs of the one before it, the same pixel
// and what the finger took up there, is in these rows or in those that are done.
void smear(Finger& finger, const std::vector<Rub>& rubs) {
    constexpr int64_t BAND = 16;
    for (size_t begin = 0, end = 0; begin < rubs.size(); begin = end) {
        bool down = false, up = false;
        int64_t top = rubs[begin].y, bottom = top;
        for (end = begin + 1; end < rubs.size(); end++) {
            const int64_t y = rubs[end].y, last = rubs[end - 1].y;
            if ((y > last && up) || (y < last && down)) break;
            down |= y > last;
            up |= y < last;
            top = std::min(top, y);
            bottom = std::max(bottom, y);
        }
        bottom += finger.side;
        const int64_t bands = (bottom - top + BAND - 1) / BAND;
        size_t from = begin;  // the first one that is not done with all of its rows
        for (int64_t i = 0; i < bands; i++) {
            const int64_t y = top + (up ? bands - 1 - i : i) * BAND;
            auto is_done = [&](const Rub& r) { return up ? r.y >= y + BAND : r.y + finger.side <= y; };
            auto has_begun = [&](const Rub& r) { return up ? r.y + finger.side > y : r.y < y + BAND; };
            while (from < end && is_done(rubs[from])) from++;
            for (size_t k = from; k < end && has_begun(rubs[k]); k++) rub(finger, rubs[k], y, y + BAND);
        }
    }
}

Carried carry(float extent) {
    Carried c;
    c.side = 2 * int64_t(std::ceil(extent)) + 2;
    c.colors.assign(size_t(4 * c.side * (c.side + 2 * ROOM)), 0);
    return c;
}

namespace {

int64_t corner(double middle, int64_t side) { return whole_number<int64_t>(std::round(middle - double(side) / 2)); }

// The square jumps on by a whole gap from stamp to stamp. If each pixel just got what lies on it, every edge in the square would leave a
// copy of itself at each of them. So it gets the mean of the places along the way, from half a gap before that one to half a gap behind.
class Around {
public:
    // For a row of the square, whose corner is at `left` on the tile.
    Around(const Carried& has, const Stamp& s, int64_t row, int64_t left) {
        if (!has.down) return;
        const int64_t x = corner(has.at.x, has.side), y = corner(has.at.y, has.side);
        const int64_t right = corner(s.x, has.side) - x, down = corner(s.y, has.side) - y;
        const int64_t aside = std::min(std::max(std::abs(right), std::abs(down)) / (2 * APART), ASIDE);
        for (int64_t i = -aside; i <= aside; i++) {
            const int64_t dx = right * i / (2 * aside + 1), dy = down * i / (2 * aside + 1);
            const float half = half_width(has.extent, float(double(y + row + dy) + 0.5 - has.at.y)), middle = float(has.at.x - double(x + dx - left));
            if (i != 0 && half < 0) continue;
            const Place place{dy * (has.side + 2 * ROOM) + dx, middle - half, middle + half};
            (i == 0 ? itself_ : others_[count_++]) = place;
            from_ = std::max(from_, place.from), end_ = std::min(end_, place.end);
        }
    }

    // For eight pixels from `x` on. `all_of` comes with what lies on them, which is at `on` in the square, and gets the mean.
    // Says for each whether the last stamp has left anything on it, 1 or 0. It may not have done so beside the tip.
    F8 mean(F8 (&all_of)[4], const float* on, int64_t plane, int x) const {
        if (float(x) > from_ && float(x + 8) < end_) {
            for (const Place* p = others_; p < others_ + count_; p++) for (int i = 0; i < 4; i++) all_of[i] += load(on + p->at + i * plane);
            if (count_ > 0) for (F8& v : all_of) v /= float(1 + count_);  // so the mean of nothing but full paint is full
            return all(1.0f);
        }
        const F8 middles = float(x) + MIDDLES;
        auto has = [&](const Place& p) { return middles > p.from && middles < p.end ? all(1.0f) : all(0.0f); };
        F8 many = all(1.0f);
        for (const Place* p = others_; p < others_ + count_; p++) {
            if (float(x + 8) <= p->from || float(x) >= p->end) continue;
            const F8 one = has(*p);
            many += one;
            for (int i = 0; i < 4; i++) all_of[i] += load(on + p->at + i * plane) * one;
        }
        for (F8& v : all_of) v /= many;
        return has(itself_);
    }

private:
    struct Place {
        int64_t at = 0;                      // the way there from the place that lies on the pixel
        float from = -1.0e9f, end = 1.0e9f;  // the pixels of the row that have it, as the last stamp has been there
    };
    Place itself_, others_[2 * ASIDE];
    int count_ = 0;
    float from_ = -1.0e9f, end_ = 1.0e9f;  // the pixels that have all of them
};

}  // namespace

void smudge(const Planes& to, const Pixels& before, Patch on, const Kit& kit, const Stamp& s, const Carried& has, Carried& next, double ox,
            double oy) {
    const int64_t side = has.side, stride = side + 2 * ROOM, plane = side * stride;
    const int64_t left = corner(s.x, side) - whole_number<int64_t>(ox), top = corner(s.y, side) - whole_number<int64_t>(oy);
    const float middle = float(s.x - ox), flow = has.down ? s.flow : 0, keeps = has.down ? s.keeps : 0;
    Strength strength(on, kit, s, ox, oy);
    for (int y = int(std::max<int64_t>(0, top)); y < std::min<int64_t>(SIDE, top + side); y++) {
        const float half = half_width(s.takes, float(oy + y + 0.5 - s.y));
        const int from = std::max({0, int(left), int(middle - half)}), end = std::min({SIDE, int(left + side), int(middle + half) + 1});
        if (from >= end) continue;
        const float* const much = strength.all_of(y);
        const Around around(has, s, y - top, left);
        for (int x = from & ~7; x < end; x += 8) {
            const int at = y * SIDE + x;
            const int64_t place = (y - top) * stride + ROOM + x - left;
            const float* const carried = has.colors.data() + place;
            const U8 old = before.empty() ? all(0u) : load(before.data() + at);
            F8 lies[4], comes[4], laid[4];  // on the pixels, by the brush and by the stroke so far
            for (int i = 0; i < 4; i++) comes[i] = lies[i] = load(carried + i * plane), laid[i] = load(to.color + at + i * AREA);
            const F8 there = around.mean(comes, carried, plane, x), stays = there * keeps;
            const F8 covers = load(to.amount + at), k = load(much + x) * flow * there;
            const bool lays = to.touch(at, !is_zero(k));  // where there is nothing of the tip, it only takes up
            if (lays) store(to.amount + at, covers + (1.0f - covers) * k);
            for (int i = 0; i < 4; i++) {
                const F8 now = channel8(old, i * 8) * (i < 3 ? 1 : 1.0f / 255) * (1.0f - covers) + laid[i], after = now + (lies[i] - now) * stays;
                if (lays) store(to.color + at + i * AREA, laid[i] + (comes[i] - laid[i]) * k);
                // It would never get to 0, but to numbers so small that they take the processor many times as long.
                store(next.colors.data() + place + i * plane, after > 1.0e-20f ? after : all(0.0f));
            }
        }
    }
}

}  // namespace paint
