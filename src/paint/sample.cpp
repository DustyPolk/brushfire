#include "paint/sample.hpp"

#include <cmath>
#include <limits>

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

// A pixel, added up along parallel lines, gives a trapezoid that is `p + q` wide below and `p - q` above. This is how much of it lies
// before a place, which is counted from the middle, and what all places in there come to.
struct Part { double much = 0, places = 0; };
Part before(double at, double p, double q) {
    const double corner = (p + q) / 2 - std::abs(at), square = corner * corner;
    const Part part = corner < q ? Part{square / (2 * p * q), square * (corner / 3 - (p + q) / 4) / (p * q)}
                                 : Part{(corner - q / 2) / p, (at * at - p * p / 4 - q * q / 12) / (2 * p)};
    return {at > 0 ? 1 - part.much : part.much, part.places};
}

// Places all over a pixel, from its middle: no two of them in the same row or column, and all about as far from their neighbors.
constexpr std::array<Reader::Spot, 8> ALL_OVER = [] {
    std::array<Reader::Spot, 8> out;
    for (int i = 0; i < 8; i++) out[size_t(i)] = {{(i + 0.5) / 8 - 0.5, (i * 3 % 8 + 0.5) / 8 - 0.5}, 1.0 / 8};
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

    // One place is not enough if the picture is flat. Several cut the pixel into slices of the same width: each one lies in the middle
    // of its slice, and counts for as much as that is.
    const double p = std::max(std::abs(squeezed.x), std::abs(squeezed.y)), q = std::min(std::abs(squeezed.x), std::abs(squeezed.y));
    int reads = 1;
    if (most > 1.25 * least) while (reads < MOST && most * (p + q) > (reads + 0.25) * least) reads++;
    std::array<Spot, MOST> in_a_row;
    double squares = 0;
    Part last;
    for (int i = 0; i < reads; i++) {
        const Part now = before((p + q) * ((i + 1.0) / reads - 0.5), p, q);
        const double much = now.much - last.much, middle = (now.places - last.places) / much;
        in_a_row[size_t(i)] = {times(squeezed, middle), much};
        squares += middle * middle * much, last = now;
    }
    // In a pixel the mean square of all places is 1/12, whatever the direction. What the reads leave of it tells how wide each one should be.
    const double across = std::sqrt(1 - 12 * squares);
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
    // A smaller copy is blurred the long way of the tip, too, so it looks better to stay with the larger one for a while.
    std::array<double, 16> ends;
    ends.fill(-std::numeric_limits<double>::infinity());
    if (tiny < 1) add(of, {in_a_row.data(), size_t(reads)}, std::max(most * across * 0.7, least), strong * (1 - tiny), ends);
    if (tiny > 0) add(of, ALL_OVER, std::max(most * 0.25, least * 0.35), strong * tiny, ends);
    if (!repeats) find_lines(ends);
}

void Reader::find_lines(const std::array<double, 16>& ends) {
    for (size_t i = 0; i < left_.size(); i++) {
        // A pixel that is `x`, `y` from the first one goes `along * x + down * y` that way.
        const Point way = ALL_AROUND[i];
        const double along = way.x * xx_ + way.y * yx_, down = way.x * xy_ + way.y * yy_, at = way.x * u_ + way.y * v_;
        double least = -ends[i + ends.size() / 2] - at, most = ends[i] - at;
        left_[i] = -1e18, right_[i] = 1e18, steps_[i] = 0;
        if (std::abs(along) < 1e-9) {
            if (down < 0) std::swap(least, most);
            if (std::abs(down) > 0) top_ = std::max(top_, least / down), end_ = std::min(end_, most / down);
            continue;
        }
        if (along < 0) std::swap(least, most);
        left_[i] = double(x_) + least / along, right_[i] = double(x_) + most / along, steps_[i] = -down / along;
    }
}

void Reader::add(const Copies& of, std::span<const Spot> spots, double apart, double much, std::array<double, 16>& ends) {
    size_t level = 0;
    for (; level + 1 < of.levels.size() && apart >= 2; level++) apart /= 2;
    const double next = level + 1 < of.levels.size() ? clamp((apart - 1.6) / 0.4, 0.0, 1.0) : 0;
    for (const auto& [i, part] : {std::pair{level, 1 - next}, std::pair{level + 1, next}}) {
        if (!(part > 0)) continue;
        const Copies::Level& l = of.levels[i];
        const double right = l.w / w_, down = l.h / h_;
        for (const Spot& s : spots) {
            const Point off{xx_ * s.at.x + xy_ * s.at.y, yx_ * s.at.x + yy_ * s.at.y};
            places_[size_t(count_++)] = {&l, in_parts((u_ + off.x) * right - 0.5), in_parts((v_ + off.y) * down - 0.5),
                                         in_parts(xx_ * right), in_parts(yx_ * down), in_parts(xy_ * right), in_parts(yy_ * down),
                                         float(much * part * s.much) * OF_WHOLE};
            // A little more for what is rounded.
            if (!repeats_)
                for (size_t k = 0; k < ends.size(); k++) ends[k] = std::max(ends[k], l.ends[k] - dot(ALL_AROUND[k], off) + 0.02 / right);
        }
    }
}

void Reader::narrow(int y, int& from, int& to) const {
    const double below = double(y) - double(y_);
    double first = from, last = to - 1;
    if (below < top_ || below > end_) last = first - 1;
    for (size_t i = 0; i < left_.size(); i++) {
        const double step = steps_[i] * below;
        first = std::max(first, left_[i] + step), last = std::min(last, right_[i] + step);
    }
    if (first <= last) from = int(std::ceil(first)), to = int(std::floor(last)) + 1;
    else to = from;
}

float Reader::most_of_it() const {
    float all = 0;
    for (int i = 0; i < count_; i++) all += WHOLE * places_[size_t(i)].share;
    return all;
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
      grain_gain_(kit.grain_gain), grain_lift_(kit.grain_lift), gain_(stamp.gain), tip_light_(kit.light ? kit.tip_light : 0),
      grain_light_(kit.grain ? kit.grain_light : 0), rim_(rim) {
    const Point middle{stamp.x - ox, stamp.y - oy};
    auto lying = [&](const Copies& of) {
        const double half = of.levels.front().w / 2.0;
        return Reader(of, false, stamp.tip, half, middle, {half, half});
    };
    if (kit.tip) tip_ = lying(*kit.tip);
    if (kit.light) light_ = lying(*kit.light);
    if (kit.tip && kit.depth && rim) depth_ = lying(*kit.depth);
    if (!kit.tip && rim) rim_of_round();
    if (kit.grain && (stamp.depth > 0 || grain_light_ > 0)) grain_.emplace(*kit.grain, true, stamp.grain, 1, middle, Point{stamp.grain_x, stamp.grain_y});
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
void Strength::round(int y, uint32_t blocks) {
    const float uy = float(y) + 0.5f - y_, core = round_.tiny || rim_ ? -1 : half_width(round_.core, uy);
    // Blocks that are all in the core need no root.
    const uint32_t inside = core < 0 ? 0 : blocks & within_row(x_ - core, x_ + core);
    Blocks::each_run(inside, [&](int from, int to) { std::fill(much_ + from, much_ + to, 1.0f); });
    Blocks::each_run(blocks & ~inside, [&](int from, int to) {
        for (int x = from; x < to; x += 8) {
            const F8 ux = (float(x) - x_) + MIDDLES, far = root(ux * ux + uy * uy);
            const F8 much = round_.tiny ? mean(round_, ux, uy) : falloff(round_, far);
            store(much_ + x, much);
            if (rim_) store(deep_ + x, (far < touch_ ? line_ - far : much * deepest_) / line_);
        }
    });
}

// The tip is its two parts so far. Without light it covers as much as its numbers say. A quarter of the light makes all of it cover that is
// solid, and between them it goes over evenly.
void Strength::light_up(int y, int from, int to) {
    alignas(32) float light[SIDE];
    const float whole = std::min(4 * tip_light_, 1.0f);
    light_->read(y, from, to, light);
    for (int x = from; x < to; x += 8) {
        const F8 solid = load(much_ + x), white = load(light + x), much = 0.25f * solid + 0.75f * white;
        store(shade_ + x, shade_of(white / most(solid, all(1.0e-6f)), tip_light_));
        store(much_ + x, much + (solid - much) * whole);
    }
}

uint32_t Strength::row(int y, const Lies& lies, bool& any) {
    int first = on_.x0, end = on_.x1;
    if (tip_) tip_->narrow(y, first, end);
    else {
        const float half = half_width(round_.tiny ? round_.extent + 0.75f : round_.extent, float(y) + 0.5f - y_);
        if (half < 0) return 0;
        first = std::max(first, whole_number<int>(double(std::floor(x_ - half))));
        end = std::min(end, whole_number<int>(double(std::ceil(x_ + half))));
    }
    if (first >= end) return 0;
    uint32_t blocks = Blocks::between(first, end);
    if (const float past = done_.radius > 0 ? half_width(done_.radius, float(y) + 0.5f - done_.y) : -1; past >= 0)
        blocks &= ~within_row(done_.x - past, done_.x + past);
    if (lies.amount)
        if (const uint32_t left = below(lies.goal, lies.amount + y * SIDE, blocks); left != blocks) blocks = left, any = true;
    if (tip_) Blocks::each_run(blocks, [&](int from, int to) { tip_->read(y, from, to, much_); });
    else round(y, blocks);

    // Whole blocks go through the loops, but nothing beside the patch may change.
    for (int x = on_.x0 & ~7; x < on_.x0; x++) much_[x] = 0;
    for (int x = on_.x1; x % 8 != 0; x++) much_[x] = 0;
    while (blocks != 0 && is_zero(load(much_ + std::countr_zero(blocks) * 8))) blocks &= blocks - 1;
    while (blocks != 0 && is_zero(load(much_ + (31 - std::countl_zero(blocks)) * 8))) blocks &= ~(1u << (31 - std::countl_zero(blocks)));
    any |= blocks != 0;

    Blocks::each_run(blocks, [&](int from, int to) {
        if (light_) light_up(y, from, to);
        else if (grain_light_ > 0) std::fill(shade_ + from, shade_ + to, 0.0f);
        if (depth_) depth_->read(y, from, to, deep_);
        if (rim_)
            for (int x = from; x < to; x += 8) store(deep_ + x, load(much_ + x) > 0.0f ? load(deep_ + x) : all(0.0f));
        if (grain_) {
            alignas(32) float grain[SIDE];
            grain_->read(y, from, to, grain);
            if (grain_light_ > 0)
                for (int x = from; x < to; x += 8) {
                    const F8 more = shade_of(load(grain + x) * grain_gain_ + grain_lift_, grain_light_);
                    store(shade_ + x, within(load(shade_ + x) + more, all(-1.0f), all(1.0f)));
                }
            if (grain_depth_ > 0) cut_(much_, grain, from, to, grain_depth_, grain_gain_, grain_lift_);
        }
        if (gain_ != 1)
            for (int x = from; x < to; x += 8) store(much_ + x, least(load(much_ + x) * gain_, all(1.0f)));
    });
    return blocks;
}

const float* Strength::all_of(int y) {
    std::fill(much_, much_ + SIDE, 0.0f);
    if (bool any = false; y >= on_.y0 && y < on_.y1) row(y, {}, any);
    return much_;
}

}  // namespace paint
