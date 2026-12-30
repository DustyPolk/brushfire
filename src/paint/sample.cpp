#include "paint/sample.hpp"

#include <cmath>

#include "paint/numbers.hpp"

namespace paint {

namespace {

constexpr U8 LANES = {0, 1, 2, 3, 4, 5, 6, 7};
constexpr float WHOLE = 32767.0f * 16384.0f, OF_WHOLE = 1.0f / WHOLE;  // what a full texel comes to in `read_row`
static_assert(WHOLE * OF_WHOLE == 1.0f);                               // so a full tip is really full

// Each number has two halves of 16 bits. Multiplies them with those of the other one, and adds up both.
inline I8 both(U8 a, U8 b) {
#ifdef __AVX2__
    return I8(_mm256_madd_epi16(__m256i(a), __m256i(b)));
#else
    return (I8(a << 16) >> 16) * (I8(b << 16) >> 16) + (I8(a) >> 16) * (I8(b) >> 16);
#endif
}

// The texels at eight places, each with the one to its right in the upper half. The sanitizers do not see what a gather
// reads, so they get the plain loop.
inline U8 pairs(const uint16_t* from, I8 at) {
#if defined(__AVX2__) && !defined(BRUSHFIRE_SANITIZE)
    return U8(_mm256_i32gather_epi32(reinterpret_cast<const int*>(from), __m256i(at), 2));
#else
    U8 out;
    for (int i = 0; i < 8; i++) {
        uint16_t two[2] = {from[at[i]], from[at[i] + 1]};
        out[i] = uint32_t(two[0]) | uint32_t(two[1]) << 16;
    }
    return out;
#endif
}

template <bool repeats, bool adds>
void read_row(const Copies::Level& l, U8 u, U8 v, U8 u_step, U8 v_step, float share, int from, int to, float* out) {
    const uint16_t* const first = l.first();
    const U8 stride = all(uint32_t(l.stride) << 16 | 1u);
    const U8 columns = all(uint32_t(l.w - 1)), rows = all(uint32_t(l.h - 1) << 16);
    const I8 outside = all(-65536), right = all(l.w << 16), below = all(l.h << 16), last = all(l.h - 1);
    for (int x = from; x < to; x += 8, u += u_step, v += v_step) {
        U8 across, cell;  // the part of a texel, and which one: the column, and the row in the upper half
        F8 down;
        if constexpr (repeats) {
            across = u, cell = (u >> 16 & columns) | (v & rows);
            down = __builtin_convertvector(I8(v & 0xffff), F8);
        } else {
            // Whoever looks beside the picture sees the empty texels around it.
            const I8 in_u = least(most(I8(u), outside), right), in_v = least(most(I8(v), outside), below), row = least(in_v >> 16, last);
            across = U8(in_u), cell = (U8(in_u) >> 16) | U8(row) << 16;
            down = __builtin_convertvector(in_v - (row << 16), F8);
        }
        const I8 at = both(cell, stride);
        const U8 part = across >> 2 & 16383, parts = part << 16 | (16384 - part);
        const F8 top = __builtin_convertvector(both(pairs(first, at), parts), F8);
        const F8 low = __builtin_convertvector(both(pairs(first + l.stride, at), parts), F8);
        F8 much = (top + (low - top) * (down * (1.0f / 65536.0f))) * share;
        if constexpr (adds) much += load(out + x);
        store(out + x, much);
    }
}

// Places all over a pixel, from its middle: no two of them in the same row or column, and all about as far from their neighbors.
constexpr std::array<Point, 8> ALL_OVER = [] {
    std::array<Point, 8> out;
    for (int i = 0; i < 8; i++) out[size_t(i)] = {(i + 0.5) / 8 - 0.5, (i * 3 % 8 + 0.5) / 8 - 0.5};
    return out;
}();

uint32_t in_parts(double texels) { return uint32_t(uint64_t(whole_number<int64_t>(std::floor(texels * 65536 + 0.5)))); }

}  // namespace

Reader::Reader(const Copies& of, bool repeats, const Turned& way, double scale, Point at, Point texel)
    : repeats_(repeats), x_(whole_number<int64_t>(std::floor(at.x))), y_(whole_number<int64_t>(std::floor(at.y))), xx_(double(way.xx) * scale),
      xy_(double(way.xy) * scale), yx_(double(way.yx) * scale), yy_(double(way.yy) * scale), w_(of.levels.front().w), h_(of.levels.front().h) {
    // From one pixel to the next the picture goes by the most texels in one direction, and by the least across it.
    const double xs = xx_ * xx_ + yx_ * yx_, ys = xy_ * xy_ + yy_ * yy_, mixed = xx_ * xy_ + yx_ * yy_;
    const double half = (xs - ys) / 2, far = std::sqrt(half * half + mixed * mixed);
    double most = std::sqrt((xs + ys) / 2 + far), least = most > 0 ? std::abs(xx_ * yy_ - xy_ * yx_) / most : 0;
    Point squeezed = half >= 0 ? Point{half + far, mixed} : Point{mixed, far - half};  // that direction on the canvas
    const double length = std::sqrt(squeezed.x * squeezed.x + squeezed.y * squeezed.y);
    squeezed = length > 0 ? times(squeezed, 1 / length) : Point{1, 0};

    int reads = 1;
    while (reads < MOST && most > (reads + 0.25) * least) reads++;
    // So wide that the places of all pixels in a row, or in a column, follow each other evenly.
    const double wide = std::max(std::abs(squeezed.x), std::abs(squeezed.y)), across = wide / reads;
    std::array<Point, MOST> in_a_row;
    for (int i = 0; i < reads; i++) in_a_row[size_t(i)] = times(squeezed, (i + 0.5) * across - wide / 2);
    // Of a stamp that is only a few pixels long they would miss much. From 6 pixels on places all over the pixel take over.
    const double tiny = repeats ? 0 : clamp(3 - w_ / least / 2, 0.0, 1.0);

    // A tip that is too small for the places to meet it everywhere is read as if it was larger, and is weaker for it.
    double thin = 1, small = 1;
    if (!repeats) {
        thin = std::min(w_ / (most * lerp(4 * across, 1.0, tiny)), 1.0), small = std::min(w_ / least, 1.0);
        const Point step{(xx_ * squeezed.x + xy_ * squeezed.y) * (thin - small), (yx_ * squeezed.x + yy_ * squeezed.y) * (thin - small)};
        xx_ = xx_ * small + step.x * squeezed.x;
        xy_ = xy_ * small + step.x * squeezed.y;
        yx_ = yx_ * small + step.y * squeezed.x;
        yy_ = yy_ * small + step.y * squeezed.y;
    }
    const double dx = std::floor(at.x) + 0.5 - at.x, dy = std::floor(at.y) + 0.5 - at.y;
    u_ = texel.x + xx_ * dx + xy_ * dy;
    v_ = texel.y + yx_ * dx + yy_ * dy;
    most *= thin, least *= small;
    const double strong = thin * small;
    if (tiny < 1) add(of, {in_a_row.data(), size_t(reads)}, std::max(most * across, least), strong * (1 - tiny));
    if (tiny > 0) add(of, ALL_OVER, std::max(most * 0.25, least * 0.35), strong * tiny);
}

void Reader::add(const Copies& of, std::span<const Point> spots, double apart, double much) {
    size_t level = 0;
    for (; level + 1 < of.levels.size() && apart >= 2; level++) apart /= 2;
    const double next = level + 1 < of.levels.size() ? clamp((apart - 1.6) / 0.4, 0.0, 1.0) : 0;
    for (const auto& [i, part] : {std::pair{level, 1 - next}, std::pair{level + 1, next}}) {
        if (!(part > 0)) continue;
        const Copies::Level& l = of.levels[i];
        const double right = l.w / w_, down = l.h / h_;
        for (const Point& s : spots) {
            const Point off{xx_ * s.x + xy_ * s.y, yx_ * s.x + yy_ * s.y};
            places_[size_t(count_++)] = {&l, in_parts((u_ + off.x) * right - 0.5), in_parts((v_ + off.y) * down - 0.5),
                                         in_parts(xx_ * right), in_parts(yx_ * down), in_parts(xy_ * right), in_parts(yy_ * down),
                                         float(much * part / double(spots.size())) * OF_WHOLE};
            // Half a texel around each place, and a little more for what is rounded.
            room_u_ = std::max(room_u_, 0.51 / right + std::abs(off.x));
            room_v_ = std::max(room_v_, 0.51 / down + std::abs(off.y));
        }
    }
}

void Reader::narrow(int y, int& from, int& to) const {
    double first = from, last = to - 1;
    const double below = double(y) - double(y_);
    auto between = [&](double at, double step, double room, double size) {  // where `at + step * x` is on the picture
        const double least = -room - at, most = size + room - at;
        if (std::abs(step) < 1e-9) {
            if (least > 0 || most < 0) first = 1, last = 0;  // none at all
            return;
        }
        first = std::max(first, std::min(least / step, most / step));
        last = std::min(last, std::max(least / step, most / step));
    };
    between(u_ + xy_ * below - xx_ * double(x_), xx_, room_u_, w_);
    between(v_ + yy_ * below - yx_ * double(x_), yx_, room_v_, h_);
    if (first <= last) from = int(std::ceil(first)), to = int(std::floor(last)) + 1;
    else to = from;
}

void Reader::read(int y, int from, int to, float* out) const {
    const uint32_t right = uint32_t(from) - uint32_t(uint64_t(x_)), down = uint32_t(y) - uint32_t(uint64_t(y_));
    for (int i = 0; i < count_; i++) {
        const Place& p = places_[size_t(i)];
        const U8 u = p.u + p.u_right * right + p.u_down * down + p.u_right * LANES, v = p.v + p.v_right * right + p.v_down * down + p.v_right * LANES;
        const U8 u_step = all(p.u_right * 8), v_step = all(p.v_right * 8);
        if (repeats_) (i > 0 ? read_row<true, true> : read_row<true, false>)(*p.of, u, v, u_step, v_step, p.share, from, to, out);
        else (i > 0 ? read_row<false, true> : read_row<false, false>)(*p.of, u, v, u_step, v_step, p.share, from, to, out);
    }
}

namespace {

constexpr bool adds(Cut cut) { return cut >= Cut::Overlay; }

// The table in docs/brush-suite.md. What divides stops at 0 and 1 by itself, or a little depth would do as much as all of it
// wherever the grain is black or white.
template <Cut cut> inline F8 cut_by(F8 a, F8 m, float depth) {
    const F8 none = all(0.0f), full = all(1.0f), least_part = all(1.0e-6f);
    if constexpr (cut == Cut::Height) return within((a - depth * (1.0f - m)) * (1.0f / (1.0f - 0.9f * depth)), none, full);
    if constexpr (cut == Cut::LinearHeight) {
        const F8 q = a * (1.0f + 11.0f * depth), n = 1.0f - depth * (1.0f - m);
        return within(q < 1.0f ? q * n : q - 1.0f + n, none, full);
    }
    F8 r = m;
    if constexpr (cut == Cut::Multiply) r = a * m;
    if constexpr (cut == Cut::Darken) r = least(a, m);
    if constexpr (cut == Cut::ColorBurn) r = most(1.0f - (1.0f - a) / most(m, least_part), none);
    if constexpr (cut == Cut::LinearBurn) r = a + m - 1.0f;
    if constexpr (cut == Cut::Subtract) r = a - m;
    if constexpr (cut == Cut::HardMix) r = within((a + m - 1.0f) * 8.0f, none, full);
    if constexpr (cut == Cut::Overlay) r = a < 0.5f ? 2.0f * a * m : 1.0f - 2.0f * (1.0f - a) * (1.0f - m);
    if constexpr (cut == Cut::ColorDodge) r = least(a / most(1.0f - m, least_part), full);
    if constexpr (cut == Cut::Lighten) r = most(a, m);
    if constexpr (cut == Cut::Screen) r = a + m * (1.0f - a);
    if constexpr (cut == Cut::Difference) r = most(a - m, m - a);
    if constexpr (cut == Cut::Divide) r = least(a / most(m, least_part), full);
    // Where the stroke has no paint, none is added.
    if constexpr (adds(cut)) r *= least(a * 8.0f, full);
    return within(a + (r - a) * depth, none, full);
}

template <Cut cut> void cut_row(float* paint, const float* grain, int from, int to, float depth, float times, float plus) {
    for (int x = from; x < to; x += 8)
        store(paint + x, cut_by<cut>(load(paint + x), within(load(grain + x) * times + plus, all(0.0f), all(1.0f)), depth));
}

}  // namespace

Cutter cutter(Cut cut) {
    switch (cut) {
        case Cut::Multiply: return cut_row<Cut::Multiply>;
        case Cut::Darken: return cut_row<Cut::Darken>;
        case Cut::ColorBurn: return cut_row<Cut::ColorBurn>;
        case Cut::LinearBurn: return cut_row<Cut::LinearBurn>;
        case Cut::Subtract: return cut_row<Cut::Subtract>;
        case Cut::Height: return cut_row<Cut::Height>;
        case Cut::LinearHeight: return cut_row<Cut::LinearHeight>;
        case Cut::HardMix: return cut_row<Cut::HardMix>;
        case Cut::Overlay: return cut_row<Cut::Overlay>;
        case Cut::ColorDodge: return cut_row<Cut::ColorDodge>;
        case Cut::Lighten: return cut_row<Cut::Lighten>;
        case Cut::Screen: return cut_row<Cut::Screen>;
        case Cut::Difference: return cut_row<Cut::Difference>;
        case Cut::Divide: return cut_row<Cut::Divide>;
        case Cut::Normal: return cut_row<Cut::Normal>;
    }
    return cut_row<Cut::Multiply>;
}

Strength::Strength(Patch on, const Kit& kit, const Stamp& stamp, double ox, double oy, bool rim)
    : on_(on), round_(stamp.round), x_(float(stamp.x - ox)), y_(float(stamp.y - oy)),
      done_{float(stamp.done.x - ox), float(stamp.done.y - oy), float(stamp.done.radius)}, cut_(cutter(kit.cut)), grain_depth_(stamp.depth),
      grain_gain_(kit.grain_gain), grain_lift_(kit.grain_lift), gain_(stamp.gain), rim_(rim) {
    const Point middle{stamp.x - ox, stamp.y - oy};
    auto lying = [&](const Copies& of) {
        const double half = of.levels.front().w / 2.0;
        return Reader(of, false, stamp.tip, half, middle, {half, half});
    };
    if (kit.tip) tip_ = lying(*kit.tip);
    if (kit.tip && kit.depth && rim) depth_ = lying(*kit.depth);
    if (!kit.tip && rim) rim_of_round();
    if (kit.grain && stamp.depth > 0) grain_.emplace(*kit.grain, true, stamp.grain, 1, middle, Point{stamp.grain_x, stamp.grain_y});
}

// How deep a place is goes by its strength, and by the way that is left to weaker ones, as in `Gray::depth`. Near the end of a
// round tip the first is less. From where it changes by a pixel for each pixel it is the second, a straight line to the middle.
void Strength::rim_of_round() {
    const Tip& t = round_;
    deepest_ = std::max(t.core + 1.18f * t.shoulder, t.half);  // from where a quarter is left
    for (int i = 52; i >= 14; i--) {
        touch_ = t.core + float(i) * 0.05f * t.shoulder;
        if (deepest_ * falloff(t, touch_) * 2 * (touch_ - t.core) * t.sharp * t.sharp >= 1) break;
    }
    line_ = touch_ + deepest_ * falloff(t, touch_);
}

// A round tip as in `lay_dab`.
void Strength::round(int y, int from, int to) {
    const float uy = float(y) + 0.5f - y_;
    for (int x = from; x < to; x += 8) {
        const F8 ux = (float(x) - x_) + MIDDLES, far = root(ux * ux + uy * uy);
        const F8 much = round_.tiny ? mean(round_, ux, uy) : falloff(round_, far);
        store(much_ + x, much);
        if (rim_) store(deep_ + x, (far < touch_ ? line_ - far : much * deepest_) / line_);
    }
}

bool Strength::row(int y) {
    from_ = on_.x0, to_ = on_.x1;
    if (tip_) tip_->narrow(y, from_, to_);
    else {
        const float half = half_width(round_.tiny ? round_.extent + 0.75f : round_.extent, float(y) + 0.5f - y_);
        if (half < 0) return false;
        from_ = std::max(from_, whole_number<int>(double(std::floor(x_ - half))));
        to_ = std::min(to_, whole_number<int>(double(std::ceil(x_ + half))));
    }
    if (from_ >= to_) return false;
    from_ &= ~7, to_ = (to_ + 7) & ~7;

    // Blocks that need no more are left out.
    int hole = to_, on = to_;
    if (const float past = done_.radius > 0 ? half_width(done_.radius, float(y) + 0.5f - done_.y) : -1; past >= 0) {
        hole = (clamp(whole_number<int>(double(std::ceil(done_.x - past - 0.5f))), from_, to_) + 7) & ~7;
        on = std::max(hole, (clamp(whole_number<int>(double(std::floor(done_.x + past - 7.5f))), from_ - 8, to_ - 8) & ~7) + 8);
        std::fill(much_ + hole, much_ + on, 0.0f);
    }
    for (const auto& [a, b] : {std::pair{from_, hole}, std::pair{on, to_}})
        if (a < b) tip_ ? tip_->read(y, a, b, much_) : round(y, a, b);

    // Whole blocks go through the loops, but nothing beside the patch may change.
    for (int x = from_; x < on_.x0; x++) much_[x] = 0;
    for (int x = on_.x1; x < to_; x++) much_[x] = 0;
    while (from_ < to_ && is_zero(load(much_ + from_))) from_ += 8;
    while (from_ < to_ && is_zero(load(much_ + to_ - 8))) to_ -= 8;
    if (from_ == to_) return false;

    if (depth_) depth_->read(y, from_, to_, deep_);
    if (rim_)
        for (int x = from_; x < to_; x += 8) store(deep_ + x, load(much_ + x) > 0.0f ? load(deep_ + x) : all(0.0f));
    if (grain_) {
        alignas(32) float grain[SIDE];
        grain_->read(y, from_, to_, grain);
        cut_(much_, grain, from_, to_, grain_depth_, grain_gain_, grain_lift_);
    }
    if (gain_ != 1)
        for (int x = from_; x < to_; x += 8) store(much_ + x, least(load(much_ + x) * gain_, all(1.0f)));
    return true;
}

}  // namespace paint
