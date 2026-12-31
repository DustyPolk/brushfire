#include "paint/walker.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <utility>

#include "paint/chance.hpp"
#include "paint/numbers.hpp"
#include "paint/turns.hpp"
#include "paint/wet.hpp"

namespace paint {

namespace {

constexpr double LONGEST = 1500;   // of a taper, in places
constexpr float THINNEST = 0.03f;  // of a flattened tip, as a part of its width
constexpr float DENSE = 0.25f;     // with a wider spacing than this, each stamp is meant to be seen

// A recipe without what changes nothing in it. The table of the settings knows what that is.
Recipe without_idle(Recipe r) {
    for (const Setting& s : settings())
        if (s.idle(r)) s.put(r, s.get(plain()));
    return r;
}

// Goes on over a step, and says how long it is.
double pass(Point& at, const Move& s) {
    if (s.what == Move::Spray) return 0;
    const Point from = std::exchange(at, {s.to.x, s.to.y});
    return s.what == Move::Along ? length(minus(at, from)) : 0;
}

// Which way a stroke goes over the first `look` of it, or over all of it if it is shorter.
Point first_way(std::span<const Move> steps, double look) {
    const Point from{steps[0].to.x, steps[0].to.y};
    Point at = from;
    double way = 0;
    for (const Move& s : steps.subspan(1)) {
        const Point was = at;
        const double piece = pass(at, s);
        if (piece > 0 && way + piece >= look) return minus(plus(was, times(minus(at, was), (look - way) / piece)), from);
        way += piece;
    }
    return minus(at, from);
}

Link between(const Link& a, const Link& b, double t) {
    return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.pressure, b.pressure, float(t)), lerp(a.tilt, b.tilt, float(t)),
            float(turn_between(double(a.toward), double(b.toward), t)), float(turn_between(double(a.twist), double(b.twist), t)),
            lerp(a.speed, b.speed, float(t))};
}

// Whether one of these amounts is not 0.
bool any(std::initializer_list<float> amounts) {
    return std::any_of(amounts.begin(), amounts.end(), [](float v) { return v != 0; });
}

// One part of a way after another part of what is left of it.
float then(float a, float b) { return 1 - (1 - a) * (1 - b); }

// What happens to a color. Each part of a way goes from 0 to 1.
struct Change {
    float second = 0;          // toward the second color
    float hue = 0;             // round the wheel, in turns
    float far = 0, to = 0;     // toward another saturation
    float strong = 1;          // the saturation times this
    float light = 0, dark = 0; // toward white and black

    // By how hard the pen is pressed, or how far it leans.
    void by(float x, float hues, float saturation, float brightness, float seconds) {
        hue += hues * x;
        strong *= swayed(saturation, x);
        if (brightness > 0) light = then(light, brightness * x);
        else dark = then(dark, -brightness * x);
        second = then(second, seconds > 0 ? seconds * x : -seconds * (1 - x));
    }
};

// Red, green and blue go from 0 to 255.
void dye(float (&ink)[3], const float (&other)[3], const Change& c) {
    for (int i = 0; i < 3; i++) ink[i] += (other[i] - ink[i]) * c.second;
    const float most = std::max({ink[0], ink[1], ink[2]}), least = std::min({ink[0], ink[1], ink[2]}), range = most - least;
    if (range > 0) {  // a gray has no hue, so it stays gray
        const float sixth = ink[0] == most ? (ink[1] - ink[2]) / range
                          : ink[1] == most ? 2 + (ink[2] - ink[0]) / range : 4 + (ink[0] - ink[1]) / range;
        const float turned = sixth + 6 * c.hue, was = range / most;
        const float saturation = clamp((was + (c.to - was) * c.far) * c.strong, 0.0f, 1.0f);
        for (int i = 0; i < 3; i++) {
            float k = turned + float(5 - 2 * i);
            k -= 6 * std::floor(k / 6);
            ink[i] = most * (1 - saturation * clamp(std::min(k, 4 - k), 0.0f, 1.0f));
        }
    }
    for (int i = 0; i < 3; i++) ink[i] = (ink[i] + (255 - ink[i]) * c.light) * (1 - c.dark);
}

// How far a color goes toward another saturation and which one that is come from the same number.
void saturate(Change& c, float amount, float luck) {
    const float many = luck * 4096, first = std::floor(many);
    c.far = amount * first / 4096;
    c.to = many - first;
}

// How many texels the soft edges in a picture are wide, as a part of its width: along an edge that rises evenly over n
// texels, m (1 - m) comes to n / 6 for each step of 1.
double softness(const Copies& c) {
    const auto level = std::find_if(c.levels.begin(), c.levels.end(), [](const Copies::Level& l) { return l.w <= 256 && l.h <= 256; });
    double half_way = 0, steps = 0;
    for (int y = 0; y < level->h; y++) {
        const uint16_t* const row = level->first() + y * level->stride;
        for (int x = 0; x < level->w; x++) {
            const double m = row[x] / 32767.0, right = row[x + 1] / 32767.0, below = row[x + level->stride] / 32767.0;
            half_way += m * (1 - m);
            steps += length({right - m, below - m});
        }
    }
    return steps > 0 ? 6 * half_way / steps / level->w : 1;
}

// How far from its middle the picture of a tip has anything at all, as a part of half its width. Most have nothing in their corners.
// Between two texels it goes evenly, so each of them counts as far as to the middles of those around it.
double far_of(const Copies& c) {
    const auto level = std::find_if(c.levels.begin(), c.levels.end(), [](const Copies::Level& l) { return l.w <= 64; });
    const double half = level->w / 2.0;
    double most = 0;
    for (int y = 0; y < level->h; y++) for (int x = 0; x < level->w; x++) {
        const Point corner{std::abs(x + 0.5 - half) + 1, std::abs(y + 0.5 - half) + 1};
        if (level->first()[y * level->stride + x] > 0) most = std::max(most, dot(corner, corner));
    }
    return std::sqrt(most) / half;
}

}  // namespace

// What the stamps on one place have in common. Only chance tells them apart.
struct Walker::Here {
    Point at;
    float p = 1, lean = 0, v = 0;  // pressure, tilt and speed as they count, each from 0 to 1
    Nib nib{};
    Tip round;                     // a round tip that is not flattened
    float high = 1;                // of the tip, as a part of its width
    bool fades = false;            // the opacity changes along the way here
    double angle = 0;              // of the tip, in turns
    double way = 0, gap = 0;       // how far it is from the start and from the place before
    double wide = 1;               // how far the tip goes while it is over a pixel
    double pass = 0;               // how much of that time each stamp stands for
    double blurs = 0;              // and the same for its blur
    bool rests = false;            // it is the end, where the last stamp only does what is missing
    Point heading{1, 0};           // of the stroke
    float gain = 1;                // see `Stamp`
    double xx = 0, xy = 0, yx = 0, yy = 0;  // from the canvas to texels of the grain
};

Walker::Walker(const Brush& b, Colors colors, const Seen& seen, uint32_t seed)
    : is_(without_idle(*b.make)), size_(b.size), hard_(b.make->tip ? is_.hard : b.hard), flow_(b.flow), seed_(seed), zoom_(seen.zoom) {
    const double size = double(size_);
    take_tip(seen);
    take_grain();
    take_colors(colors);
    wet_ = is_.does == Does::Paint && paint::is_wet(is_.glaze);
    follows_ = wet_ || flat_ || is_.rotation != 0 || is_.lateral_jitter > 0 || is_.linear_jitter > 0 || is_.grain_rotation != 0;
    look_ = std::max(6 / zoom_, size / 10);
    if (is_.taper_size > 0 || is_.taper_opacity > 0)
        start_ = std::min(double(is_.taper_start) * size, LONGEST), end_ = std::min(double(is_.taper_end) * size, LONGEST);
    // One place more than needed, so that rounding cannot matter.
    needs_ = std::max(start_ + end_ > 0 ? start_ + end_ + 1 : 0, follows_ ? look_ : 0);
    lag_ = end_ > 0 ? end_ + 1 : 0;
    if (is_.fall_off > 0) fades_ = size * (0.5 + 60 * double((1 - is_.fall_off) * (1 - is_.fall_off)));
    for (double all : {fades_, is_.taper_opacity > 0 ? start_ : 0, is_.taper_opacity > 0 ? end_ : 0})
        if (all > 0) clearer_ = std::min(clearer_, all / 100);

    const bool rolls = weave_.grain && is_.grain_moves, blends = is_.does == Does::Blend;
    smudges_ = blends && (flow_ < 1 || !has_finger(is_));
    if (smudges_) take_strength(b.opacity);
    const bool by_chance = any({is_.size_jitter, is_.opacity_jitter, is_.lateral_jitter, is_.linear_jitter, is_.spacing_jitter, is_.stamp_hue,
                                is_.stamp_saturation, is_.stamp_lightness, is_.stamp_darkness, is_.stamp_second});
    const bool alike = !by_chance && is_.count == 1 && is_.speed_spacing <= 0 && is_.spacing <= DENSE;
    evens_ = !blends && !picture_ && !rolls && alike;
    rubs_evenly_ = smudges_ && alike && !any({is_.angle_jitter, is_.roundness_jitter, is_.width_jitter}) && !is_.flip_x && !is_.flip_y;
    adds_up_ = !blends && is_.glaze != Glaze::Light && !(is_plain() && is_.spacing >= 0.1f);
    fills_ = !picture_ && !rolls && !has_inks() && !has_rim() && (is_.glaze <= Glaze::Uniform || is_.glaze == Glaze::UniformBlending);
}

void Walker::take_tip(const Seen& seen) {
    flat_ = is_flat(is_);
    if (is_.tip) {
        picture_ = is_.tip;
        const float longer = float(std::max(picture_->w(), picture_->h()));
        across_ = float(picture_->w()) / longer, down_ = float(picture_->h()) / longer;
        far_ = far_of(picture_->tip());
    } else if (flat_) {
        // Its shoulder goes beyond the radius. So the two are laid over each other where both are a quarter as strong as
        // in the middle.
        picture_ = round_picture(hard_);
        const Tip t = tip_of(1000, hard_);
        sides_ = (t.core + 1.17f * t.shoulder) / 1000 / picture_->reach();
    }
    angle_ = double(is_.angle) / 360;
    if (is_.randomized) angle_ += double(chance(seed_, 0, Luck::StartAngle));
    if (is_.upright) turned_ = (seen.flipped ? seen.lean : -seen.lean) / (2 * std::numbers::pi), mirrored_ = seen.flipped;
}

void Walker::take_strength(float opacity) {
    strength_ = opacity;
    const float radius = widened(is_, size_ / 2, 90);
    auto half = [&](float part) { return double(std::max(radius, 0.5f / part) * sides_); };
    reach_ = picture_ ? extent_of(half(across_), half(down_)) : tip_of(radius, hard_).extent;
}

// Of a stamp, if the sides of the picture are so far from its middle. A few places are added, as smaller copies are less sharp.
float Walker::extent_of(double w, double h) const {
    if (!is_.tip) return 0.75f + float(std::max(w, h));
    const double half = 1.0 / std::max(picture_->w(), picture_->h());  // of a texel, as it goes evenly from one to the next
    return float(std::min(0.75 + length({w * (double(across_) + half), h * (double(down_) + half)}), 4 + std::max(w, h) * far_));
}

void Walker::take_grain() {
    if (!is_.grain || (is_.grain_depth <= 0 && is_.grain_light <= 0)) return;
    weave_.grain = &is_.grain->grain();
    const float rise = (1 + is_.grain_contrast) / (1.02f - is_.grain_contrast);
    weave_.gain = is_.grain_inverted ? -rise : rise;
    weave_.lift = 0.5f + is_.grain_brightness - 0.5f * weave_.gain;
    // It is stretched to a power of two.
    const double wide = double(is_.grain_scale) * (1 + double(is_.grain_zoom) * (double(size_) / 256 - 1));
    const Copies::Level& all = weave_.grain->levels[0];
    weave_.x = double(all.w) / is_.grain->w() / wide, weave_.y = double(all.h) / is_.grain->h() / wide;
    offset_ = {double(chance(seed_, 0, Luck::OffsetX)) * all.w, double(chance(seed_, 0, Luck::OffsetY)) * all.h};
}

void Walker::take_colors(Colors colors) {
    for (int i = 0; i < 3; i++) ink_[i] = float(colors.first >> (8 * i) & 0xff), other_[i] = float(colors.second >> (8 * i) & 0xff);
    inks_ = any({is_.stamp_hue, is_.stamp_saturation, is_.stamp_lightness, is_.stamp_darkness, is_.stamp_second}) ||
            any({is_.pressure_hue, is_.pressure_saturation, is_.pressure_brightness, is_.pressure_second}) ||
            any({is_.tilt_hue, is_.tilt_saturation, is_.tilt_brightness, is_.tilt_second}) ||
            is_.tip_light > 0 || (is_.grain_moves && is_.grain_light > 0);
    if (!any({is_.stroke_hue, is_.stroke_saturation, is_.stroke_lightness, is_.stroke_darkness, is_.stroke_second})) return;
    Change c;
    c.second = is_.stroke_second * chance(seed_, 0, Luck::StrokeSecond);
    c.hue = is_.stroke_hue * sway(seed_, 0, Luck::StrokeHue) / 2;
    saturate(c, is_.stroke_saturation, chance(seed_, 0, Luck::StrokeSaturation));
    c.light = is_.stroke_lightness * chance(seed_, 0, Luck::StrokeLightness);
    c.dark = is_.stroke_darkness * chance(seed_, 0, Luck::StrokeDarkness);
    dye(ink_, other_, c);
}

Nib Walker::nib(float pressure, float tilt) const {
    const float p = is_.pressure.at(pressure);
    return {widened(is_, size_ * 0.5f * swayed(is_.pressure_size, p), tilt),
            swayed(is_.pressure_opacity, p) * (1 - is_.tilt_opacity * lean_of(is_, tilt)), flow_ * swayed(is_.pressure_flow, p)};
}

bool Walker::gets_more(const Link& dot, float pressure) const {
    // Leaning can make a dot wider but weaker, or smaller. So only the pressure counts, and the lean is that of the start.
    const Nib n = nib(pressure, dot.tilt), was = nib(dot.pressure, dot.tilt);
    if (n.radius > was.radius + std::min(0.2f, 0.02f * size_) || n.opacity > was.opacity + 0.04f || n.flow > was.flow + 0.04f * flow_) return true;
    const bool looks = any({is_.pressure_bleed, is_.pressure_roundness, is_.grain_depth_pressure, is_.pressure_hue, is_.pressure_saturation,
                            is_.pressure_brightness, is_.pressure_second});
    return looks && is_.pressure.at(pressure) > is_.pressure.at(dot.pressure) + 0.04f;
}

bool Walker::is_plain() const {
    if (picture_ || weave_.grain || is_.second || has_inks() || has_rim() || any({is_.threshold, is_.pressure_bleed, is_.tilt_bleed})) return false;
    return (is_.glaze == Glaze::Uniform || is_.glaze == Glaze::UniformBlending) && is_.tone == Tone::Normal && !smudges_;
}

Kit Walker::kit() const {
    Kit k;
    k.glaze = is_.glaze;
    if (picture_) k.tip = &picture_->tip(), k.across = std::min(across_, float(far_)), k.down = std::min(down_, float(far_));
    if (is_.tip_light > 0) k.tip = &picture_->lit().solid, k.light = &picture_->lit().light, k.tip_light = is_.tip_light;
    if (picture_ && has_rim()) k.depth = &picture_->depth();
    if (!is_.grain_moves) return k;
    k.grain = weave_.grain, k.cut = is_.grain_cut, k.grain_gain = weave_.gain, k.grain_lift = weave_.lift, k.grain_light = is_.grain_light;
    return k;
}

Finish Walker::finish() const {
    Finish f;
    if (is_.does == Does::Paint) f.paint = 0xff000000u;
    for (int i = 0; i < 3 && is_.does == Does::Paint; i++) f.paint |= uint32_t(ink_[i] + 0.5f) << (8 * i);
    f.tone = is_.tone;
    f.mixes = wet_ || smudges_;
    f.wet = is_.wet_edges, f.burnt = is_.burnt_edges, f.burnt_tone = is_.burnt_tone;
    f.second = is_.second_cut;
    if (!is_.grain_moves) {
        f.grain = weave_.grain, f.cut = is_.grain_cut, f.depth = is_.grain_depth, f.grain_gain = weave_.gain, f.grain_lift = weave_.lift;
        f.light = is_.grain_light;
        f.lies = {float(weave_.x), 0, 0, float(weave_.y)};
    }
    if (is_.threshold <= 0) return f;
    // As steep as it takes to leave one smooth pixel of a soft edge.
    const Tip t = tip_of(size_ / 2, hard_);
    double sharp = picture_ ? softness(picture_->tip()) * double(size_ * sides_) : double(t.extent - t.core) / 2;
    if (weave_.grain && is_.grain_depth > 0) sharp = clamp(softness(*weave_.grain) * weave_.grain->levels[0].w / weave_.x, sharp, 2 * sharp);
    f.level = is_.threshold, f.sharp = float(sharp);
    return f;
}

// The way

size_t Walker::settled(std::span<const Move> next) const {
    if (!waits()) return next.size();
    double whole = foot_.way, way = foot_.way;
    Point at{foot_.at.x, foot_.at.y};
    for (const Move& s : next) whole += pass(at, s);
    if (!foot_.down && whole < needs_) return 0;
    at = {foot_.at.x, foot_.at.y};
    for (size_t n = 0; n < next.size(); n++) {
        way += pass(at, next[n]);
        if (whole - way < lag_) return n;
    }
    return next.size();
}

bool Walker::go(std::span<const Move> next, size_t n, std::vector<Stamp>& out) {
    bool any = false;
    for (size_t i = 0; i < n; i++) {
        const Link& to = next[i].to;
        switch (next[i].what) {
            case Move::Down:
                foot_.at = to;
                foot_.down = true;
                // With no chance in it, the grain is on the same places in all strokes, as if it lay still.
                foot_.roll = is_.grain_offset ? offset_ : times({weave_.x * to.x, weave_.y * to.y}, double(is_.grain_movement));
                foot_.rolled = {to.x, to.y};
                foot_.turn = mirrored_ ? turned_ + 0.5 : -turned_;  // to the right, as `on_screen` says it
                if (follows_) foot_.first = first_way(next.subspan(i), look_), foot_.marks = {{{to.x, to.y}, 0}};
                place(to, 0, 0, out);
                break;
            case Move::Along:
                if (along(to, out)) any = true;
                break;
            case Move::Held:
                foot_.at = to;
                break;
            case Move::Spray:
                foot_.last = foot_.way - foot_.gap;  // as if it had come from the last one
                place(to, foot_.way, 0, out);
                foot_.gone = -far(foot_.at, to);  // the next one along the way is a gap from here
                break;
        }
    }
    return any;
}

void Walker::end(std::span<const Move> next, std::vector<Stamp>& out) {
    double whole = foot_.way;
    Point at{foot_.at.x, foot_.at.y};
    for (const Move& s : next) whole += pass(at, s);
    foot_.whole = whole;
    if (whole < start_ + end_) foot_.widest = start_ * (whole / (start_ + end_));
    go(next, next.size(), out);
    // A last one at the very end, if the one before is not there already. It is weaker, as it has less of the way to do. Things with light
    // and shade are solid, so there is none for them.
    if ((is_.does != Does::Blend || smudges_) && is_.spacing <= DENSE && is_.tip_light <= 0 && foot_.gone > 0.25) {
        int halvings = foot_.halvings;
        for (double part = foot_.gap; part > 1.4 * foot_.gone; part /= 2) halvings++;
        place(foot_.at, foot_.way, halvings, out);
    }
    // What wet paint does while the tip goes over a pixel is shared out among the stamps there. Where the stroke ends, one more does the
    // rest of it. So a dot is like a piece of a line, and the end gets as soft as the sides.
    if (wet_ && (is_.attack < 1 || is_.blur > 0)) place(foot_.at, foot_.way, 0, out, true);
}

// How far it is from one place to another, for the gap between stamps. Those of one pixel go by columns or rows, whichever
// are more: so each gets one stamp, and a line that slopes is as even as a level one.
double Walker::far(const Link& a, const Link& b) const {
    const double dx = b.x - a.x, dy = b.y - a.y;
    return foot_.square ? std::max(std::abs(dx), std::abs(dy)) : std::hypot(dx, dy);
}

// Walks one piece of the way. Says whether it came to a place for stamps.
bool Walker::along(const Link& to, std::vector<Stamp>& out) {
    const Link from = foot_.at;
    const double len = far(from, to), way = foot_.way, whole = std::hypot(to.x - from.x, to.y - from.y);
    if (follows_) {
        foot_.marks.push_back({{to.x, to.y}, way + whole});
        while (foot_.marks.size() > 2 && foot_.marks[1].way <= way - look_) foot_.marks.erase(foot_.marks.begin());
    }
    double done = 0;
    bool any = false;
    while (len > 0) {
        double step = std::max(foot_.gap - foot_.gone, 0.0);
        // A stroke that is all taper gets a stamp where it is widest, whatever the gap. Or else a dot for which the hand
        // slipped a little would be nothing but two thin ends.
        bool widest = false;
        if (foot_.widest > 0 && foot_.widest <= way + whole) {
            const double there = clamp((foot_.widest - way) * (len / whole) - done, 0.0, std::max(len - done, 0.0));
            if (there <= step) step = there, widest = true;
        }
        if (!(len - done >= step)) break;
        done += step;
        foot_.gone = 0;
        const double t = done / len;
        place(between(from, to, t), way + t * whole, widest ? 0 : foot_.halvings, out);
        if (widest) foot_.widest = 0;
        any = true;
    }
    foot_.gone += len - done;
    foot_.way = way + whole;
    foot_.at = to;
    return any;
}

void Walker::place(const Link& l, double way, int halvings, std::vector<Stamp>& out, bool rests) {
    Here h = here(l, way);
    h.way = way, h.rests = rests, h.gap = rests ? 0 : way - std::exchange(foot_.last, way);
    h.wide = std::max(2 * double(h.nib.radius), 1.0);
    h.pass = (rests ? std::max(1 - way / h.wide, 0.0) : h.gap / h.wide) / is_.count;
    // A blur has no edges that anybody could see. So where stamps lie close, only some of them do it, and for the others as well.
    foot_.sharp += rests ? std::max(1 - way / h.wide, 0.5) : h.gap / h.wide;
    if (foot_.sharp >= 0.2) h.blurs = std::exchange(foot_.sharp, 0) / is_.count;
    const uint32_t first = 16 * foot_.places++;
    int count = is_.count;
    if (is_.count_jitter > 0) count = std::max(int(float(count) * (1 - is_.count_jitter * chance(seed_, first, Luck::Count)) + 0.5f), 1);
    for (int i = 0; i < count; i++) add(h, first + uint32_t(i), halvings, out);
    measure(h, first);
}

// 0 at both ends of the stroke, and 1 where neither taper is any more.
float Walker::taper(double way) const {
    // They shrink to fit into a stroke that is shorter. A dot has no ends at all.
    const double fit = std::min(foot_.whole / (start_ + end_), 1.0);
    auto rise = [&](double far, double all) {
        if (all <= 0 || far >= all) return 1.0f;
        const float x = float(std::max(far, 0.0) / all), arch = x * (2 - x);  // it joins the rest of the stroke without a corner
        return (1 - is_.taper_tip) * arch + is_.taper_tip * std::sqrt(arch);
    };
    return rise(way, start_ * fit) * rise(foot_.whole - way, end_ * fit);
}

// Which way the stroke goes: to this place from the one that was `look_` before it.
Point Walker::toward(double way) const {
    if (way <= look_) return foot_.first;
    const std::vector<Mark>& marks = foot_.marks;
    auto place_at = [&](double w) {
        size_t i = marks.size() - 1;
        while (i > 1 && marks[i - 1].way >= w) i--;
        const Mark &a = marks[i - 1], &b = marks[i];
        return plus(a.at, times(minus(b.at, a.at), (w - a.way) / (b.way - a.way)));
    };
    return minus(place_at(way), place_at(way - look_));
}

// An angle on the canvas as it is on the screen, for a tip that stays upright there. For the others it stays what it is.
double Walker::on_screen(double turn) const { return turned_ + (mirrored_ ? 0.5 - turn : turn); }

// What a stamp is like

Walker::Here Walker::here(const Link& l, double way) {
    Here h;
    h.at = {l.x, l.y};
    h.p = is_.pressure.at(l.pressure);
    h.lean = lean_of(is_, l.tilt);
    const double pace = double(l.speed) * zoom_;
    h.v = float(pace / (pace + 1.2));

    h.nib = nib(l.pressure, l.tilt);
    if (is_.speed_size != 0) h.nib.radius *= swayed(is_.speed_size, 1 - h.v);
    if (is_.speed_opacity != 0) h.nib.opacity *= swayed(is_.speed_opacity, 1 - h.v);
    if (start_ + end_ > 0) {
        const float gone = 1 - taper(way);
        h.nib.radius *= 1 - is_.taper_size * gone;
        h.nib.opacity *= 1 - is_.taper_opacity * gone;
        h.fades = is_.taper_opacity * gone > 0;
    }
    if (fades_ > 0) h.nib.opacity *= float(std::max(1 - way / fades_, 0.0)), h.fades = true;
    if (is_.pressure_bleed > 0 || is_.tilt_bleed > 0) h.gain = 1 / (1 - 0.95f * std::min(is_.pressure_bleed * h.p + is_.tilt_bleed * h.lean, 1.0f));

    if (follows_) {
        if (const Point to = toward(way); length(to) > 0) {
            foot_.heading = times(to, 1 / length(to));
            foot_.turn = turn_between(foot_.turn, turns_of(to), 1);
        }
        h.heading = foot_.heading;
    }
    if (picture_) {
        h.angle = angle_ + double(is_.rotation) * on_screen(foot_.turn);
        if (is_.turned_by == Turner::Lean) h.angle += on_screen(double(l.toward));
        if (is_.turned_by == Turner::Twist) h.angle += turned_ + double(mirrored_ ? -l.twist : l.twist);
        h.high = std::max(is_.roundness * swayed(is_.pressure_roundness, h.p) * swayed(is_.tilt_roundness, 1 - h.lean), THINNEST);
    } else h.round = round_of(h.nib.radius);

    if (weave_.grain && is_.grain_moves) {
        const Point t = is_.grain_rotation != 0 ? heading(double(is_.grain_rotation) * foot_.turn) : Point{1, 0};
        h.xx = weave_.x * t.x, h.xy = weave_.x * t.y, h.yx = -weave_.y * t.y, h.yy = weave_.y * t.x;
        const Point on = times(minus(h.at, std::exchange(foot_.rolled, h.at)), double(is_.grain_movement));
        foot_.roll = plus(foot_.roll, {h.xx * on.x + h.xy * on.y, h.yx * on.x + h.yy * on.y});
    }
    return h;
}

Tip Walker::round_of(float radius) const {
    return size_ <= 1 && radius <= 0.5f && is_.does != Does::Blend ? PIXEL : tip_of(radius, hard_);
}

// Adds a stamp if there is anything of it to see.
void Walker::add(const Here& h, uint32_t number, int halvings, std::vector<Stamp>& out) {
    Nib n = h.nib;
    if (is_.size_jitter > 0) n.radius *= 1 - is_.size_jitter * chance(seed_, number, Luck::Size);
    if (is_.opacity_jitter > 0) n.opacity *= 1 - is_.opacity_jitter * chance(seed_, number, Luck::Opacity);
    if (n.radius <= 0 || far_ <= 0) return;  // the picture of a tip can be all black
    if (is_.does != Does::Blend && (n.flow <= 0 || n.opacity <= 0)) return;

    Stamp& s = out.emplace_back();
    s.x = h.at.x, s.y = h.at.y;
    if (is_.lateral_jitter > 0 || is_.linear_jitter > 0) {
        const double wide = 2 * double(h.nib.radius);
        const double beside = is_.lateral_jitter > 0 ? wide * double(is_.lateral_jitter * sway(seed_, number, Luck::Across)) : 0;
        const double ahead = is_.linear_jitter > 0 ? wide * double(is_.linear_jitter * sway(seed_, number, Luck::Along)) : 0;
        s.x += h.heading.x * ahead - h.heading.y * beside, s.y += h.heading.y * ahead + h.heading.x * beside;
    }
    s.flow = n.flow, s.opacity = n.opacity, s.gain = h.gain;
    if (smudges_) put_strength(s, h);
    s.halvings = is_.glaze == Glaze::Light ? 0 : halvings;
    if (picture_) turn_tip(s, h, n.radius, number);
    else {
        s.round = n.radius == h.nib.radius ? h.round : round_of(n.radius);
        s.extent = s.round.extent;
    }
    if (weave_.grain && is_.grain_moves) put_grain(s, h, number);
    if (inks_ || wet_) put_ink(s, h, number);
    if (wet_) put_water(s, h, number);
    if (!fills_) return;
    // What the last full stamp covered needs no more from one that is no stronger. Half a pixel inside of it, so that
    // rounding cannot matter.
    if (foot_.filled.radius > 0 && foot_.filled_to >= n.opacity) s.done = foot_.filled;
    if (n.flow >= 1 && !s.round.tiny) foot_.filled = {s.x, s.y, double(s.round.core) - 0.5}, foot_.filled_to = n.opacity;
}

double Walker::angle_of(const Here& h, uint32_t number) const {
    return is_.angle_jitter > 0 ? h.angle + double(is_.angle_jitter * sway(seed_, number, Luck::Angle)) / 2 : h.angle;
}

// Lays the picture of the tip onto the canvas.
void Walker::turn_tip(Stamp& s, const Here& h, float radius, uint32_t number) const {
    float wide = radius, high = h.high;
    if (is_.width_jitter > 0) wide *= std::max(1 - is_.width_jitter * chance(seed_, number, Luck::Width), THINNEST);
    if (is_.roundness_jitter > 0) high = std::max(high * (1 - is_.roundness_jitter * chance(seed_, number, Luck::Height)), THINNEST);
    high *= radius;
    // What is thinner than a pixel gets as wide as one, and so much fainter.
    if (wide * across_ < 0.5f) s.flow *= 2 * wide * across_, wide = 0.5f / across_;
    if (high * down_ < 0.5f) s.flow *= 2 * high * down_, high = 0.5f / down_;

    const double w = double(wide * sides_), t = double(high * sides_);
    const Point e = heading(angle_of(h, number));
    double xx = e.x / w, xy = e.y / w, yx = -e.y / t, yy = e.x / t;
    if (is_.flip_x && chance(seed_, number, Luck::FlipX) < 0.5f) xx = -xx, xy = -xy;
    if (is_.flip_y && chance(seed_, number, Luck::FlipY) < 0.5f) yx = -yx, yy = -yy;
    if (is_.upright) {  // so far it lies on the screen, and the canvas lies there turned
        const Point c = heading(turned_);
        const double m = mirrored_ ? -1 : 1;
        auto turn = [&](double& x, double& y) {
            const double was = x;
            x = m * (was * c.x + y * c.y), y = y * c.x - was * c.y;
        };
        turn(xx, xy), turn(yx, yy);
    }
    s.tip = {float(xx), float(xy), float(yx), float(yy)};
    s.extent = extent_of(w, t);
}

void Walker::put_grain(Stamp& s, const Here& h, uint32_t number) const {
    s.grain = {float(h.xx), float(h.xy), float(h.yx), float(h.yy)};
    // One that is thrown off the way is on another place of the grain as well.
    const Point off = times({s.x - h.at.x, s.y - h.at.y}, double(is_.grain_movement));
    const Point on = plus(foot_.roll, {h.xx * off.x + h.xy * off.y, h.yx * off.x + h.yy * off.y});
    const Copies::Level& all = weave_.grain->levels[0];
    s.grain_x = float(on.x - std::floor(on.x / all.w) * all.w), s.grain_y = float(on.y - std::floor(on.y / all.h) * all.h);
    float part = swayed(is_.grain_depth_pressure, h.p) * swayed(is_.grain_depth_tilt, h.lean);
    if (is_.grain_depth_jitter > 0) part *= 1 - is_.grain_depth_jitter * chance(seed_, number, Luck::Depth);
    s.depth = is_.grain_depth * std::max(part, is_.grain_depth_least);
}

void Walker::put_ink(Stamp& s, const Here& h, uint32_t number) const {
    Change c;
    if (is_.stamp_second > 0) c.second = is_.stamp_second * chance(seed_, number, Luck::Second);
    if (is_.stamp_hue > 0) c.hue = is_.stamp_hue * sway(seed_, number, Luck::Hue) / 2;
    if (is_.stamp_saturation > 0) saturate(c, is_.stamp_saturation, chance(seed_, number, Luck::Saturation));
    if (is_.stamp_lightness > 0) c.light = is_.stamp_lightness * chance(seed_, number, Luck::Lightness);
    if (is_.stamp_darkness > 0) c.dark = is_.stamp_darkness * chance(seed_, number, Luck::Darkness);
    c.by(h.p, is_.pressure_hue, is_.pressure_saturation, is_.pressure_brightness, is_.pressure_second);
    c.by(h.lean, is_.tilt_hue, is_.tilt_saturation, is_.tilt_brightness, is_.tilt_second);
    for (int i = 0; i < 3; i++) s.ink[i] = ink_[i];
    dye(s.ink, other_, c);
}

// How strongly a stamp rubs. The opacity says that for the gaps of the finger. For each part that the brush lays of its paint it loses
// so and so much of it, and that does not depend on the gap. So it drags the paint as far with any other one. It always loses some, or
// a strong brush would drag the same paint for ever.
void Walker::put_strength(Stamp& s, const Here& h) const {
    const double strength = double(clamp(s.opacity * strength_, 0.0f, 1.0f));
    const double lays = 1 - power(1 - strength, h.gap / h.wide / is_.count / double(FINGER));
    const double loses = strength > 0 ? lays * std::max((1 - strength) / strength, 0.1) : 1;
    s.flow *= float(lays);
    s.keeps = float(std::max(1 - loses, 0.0));
}

// What the settings of wet paint come to for this stamp. docs/brush-suite.md has the formulas.
void Walker::put_water(Stamp& s, const Here& h, uint32_t number) const {
    Wet& w = s.wet;
    const double size = double(size_), pull = double(is_.pull), step = h.gap / h.wide / is_.count;
    w.along = h.heading;
    w.gap = float(h.gap), w.moved = h.way > 0, w.builds = is_.attack < 1;
    // Stamps that lie side by side, or with gaps between them, do not go over into each other.
    if (is_.count == 1 && is_.spacing <= DENSE && is_.lateral_jitter <= 0 && is_.linear_jitter <= 0) w.seam = w.gap;
    w.swaps = 1 - float(fade(step * (1 - 0.95 * pull)));
    w.fills = 1 - float(fade(2 * step));
    w.stains = 0.7f * is_.pull;
    w.grade = is_.grade;

    const double run = is_.charge > 0 ? h.way * double((1 - is_.charge) / is_.charge) / (8 * size) : 0;
    const float left = is_.charge > 0 ? float(fade(run * run)) : 0;
    // More and less water lies in patches on the brush: from one knot to the next, and longer along the way.
    const double along = 1.5 * h.way / size, first = std::floor(along);
    const float part = float(along - first), soft = part * part * (3 - 2 * part);
    for (int i = 0; i < Wet::KNOTS; i++) {
        const uint32_t patch = uint32_t(int64_t(first)) * Wet::KNOTS + uint32_t(i);
        const float more = lerp(sway(seed_, patch, Luck::Water), sway(seed_, patch + Wet::KNOTS, Luck::Water), soft);
        w.fresh[i] = left * (1 - clamp(is_.dilution + is_.wetness_jitter * more, 0.0f, 1.0f));
    }

    if (is_.attack < 1) s.flow *= 1 - float(fade(0.7 * double(is_.attack / (1 - is_.attack)) * std::ldexp(h.pass, std::max(s.halvings, 0))));
    else if (h.rests) s.flow = 0;  // all of the paint has stuck at once
    if (is_.blur <= 0 || h.blurs <= 0) return;
    const float runs = is_.blur * (1 - is_.blur_jitter * chance(seed_, number, Luck::Blur));
    w.blur = std::max(std::max(runs / 4, 1.0f / 16) * float(h.wide), 1.0f);
    w.blurs = std::min(4 * runs, 1.0f) * (1 - float(fade(4 * h.blurs)));
    s.extent += w.blur;
}

// How far it is to the next place, and for how much its stamps count. This goes by the brush at this place, not by what
// chance makes of single stamps. Only the angle counts, or a tip that lies any way at all would have to be as wide as if
// it always lay the same way.
void Walker::measure(const Here& h, uint32_t number) {
    const bool blends = is_.does == Does::Blend, full = h.nib.flow >= 1;
    const double least = blends || h.round.square ? 1 : 0.5;
    double wide = 2 * double(h.nib.radius);
    if (flat_) {  // what counts is how wide it is along the way
        const Point e = heading(angle_of(h, number) - on_screen(foot_.turn));
        wide /= length({e.x, e.y / double(h.high)});
    }
    double part = double(is_.spacing);
    if (rubs_evenly_) part = std::min(part, double(FINGER));
    if (is_.spacing_jitter > 0) part *= 1 + 2 * double(is_.spacing_jitter * chance(seed_, number, Luck::Gap));
    if (is_.speed_spacing > 0) part *= 1 + 3 * double(is_.speed_spacing * h.v);
    foot_.square = h.round.square;
    foot_.halvings = 0;
    foot_.gap = std::max(part * wide, least);
    // Stamps that are closer than half a pixel would only take time. So the gap is doubled, and each counts for as many
    // more, unless one alone covers all that it can. Thinner ones than two pixels cover more than their part already.
    const bool enough = !picture_ && h.round.crisp && full;
    if (part * std::max(wide, 2.0) < least && adds_up_ && !h.round.square && !enough)
        for (foot_.gap = part * std::max(wide, 2.0); foot_.gap < least; foot_.gap *= 2) foot_.halvings--;
    // Large hard tips would leave bumps along the edge with their gap. With less flow the stamps show anyway, as in
    // Photoshop.
    if (!evens_ || !full) return;
    const double shoulder = double(h.round.shoulder), even = 1.2 * std::sqrt(0.8 * double(h.nib.radius) * shoulder);
    for (; foot_.gap > even && foot_.gap >= 2 * least; foot_.gap /= 2)
        if (!h.round.crisp) foot_.halvings++;  // the edge of a solid one would get too thin
    // And where the stroke fades they would leave rings, if each of them is much clearer than the one before.
    if (!h.fades) return;
    for (; foot_.gap > std::max(clearer_, shoulder) && foot_.gap >= 2 * least; foot_.gap /= 2) foot_.halvings++;
}

Brush second_of(const Brush& b) {
    Recipe r = as_second(*b.make->second);
    if (r.grain && !r.grain_moves) {
        // There is no place where it could be cut out of all stamps at once. So it lies still under each of them.
        r.grain_moves = true, r.grain_offset = false;
        r.grain_movement = 1, r.grain_rotation = 0;
        r.grain_depth_pressure = r.grain_depth_tilt = r.grain_depth_jitter = 0;
    }
    return {std::make_shared<const Recipe>(r), b.size * b.make->second_size, 1, 0, r.hard, r.flow};
}

}  // namespace paint
