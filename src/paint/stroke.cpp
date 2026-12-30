#include "paint/stroke.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "paint/numbers.hpp"

namespace paint {

namespace {

// An airbrush that has left no dab for so long leaves one where it is. So it goes on while it rests, or hardly moves,
// and adds no spots to a line that is drawn faster.
constexpr uint64_t SPRAY_NS = 100'000'000;
constexpr size_t STILL = 1000;  // places after which a pen that only trembles is drawing

uint32_t seed_of(const Touch& t) {
    uint64_t h = t.at_ns;
    for (double v : {t.x, t.y}) h = (h ^ uint64_t(whole_number<int64_t>(v * 256))) * 0x9e3779b97f4a7c15u;
    return uint32_t(h >> 32);
}

Steady steady(const Brush& b, const Seen& seen) {
    const Recipe& r = *b.make;
    return {b.smooth, r.stabilization, r.motion_filtering, r.expression, r.pressure_smoothing, seen.zoom};
}

}  // namespace

// port: stroke
Stroke::Stroke(Brush b, Colors colors, bool locked, Seen seen, Touch t, const std::vector<float>& grain, Sheet& sheet, const Stencil* area)
    : brush_(std::move(b)), is_(*brush_.make), colors_(colors), paint_(is_.does == Does::Erase ? 0 : colors.first | 0xff000000u), keeps_(locked),
      seen_(seen), seed_(seed_of(t)), trail_(steady(brush_, seen), t), foot_{.at = trail_.tip()}, down_{t.x, t.y}, sprays_ns_(t.at_ns + SPRAY_NS),
      grain_(grain), sheet_(sheet), area_(area) {
    trace_ = {foot_.at};
}

// Sets the first dab, or two of an airbrush, as Photoshop does with a click.
void Stroke::touch_down() {
    foot_.gone = 0;
    dab(foot_.at, 0);
    if (is_.sprays) dab(foot_.at, 0);
    dot_ = {foot_.at.pressure, foot_.at.tilt};
}

Stroke::Nib Stroke::nib(float pressure, float tilt) const {
    const float p = is_.pressure.at(pressure);
    return {widened(is_, brush_.size * 0.5f * swayed(is_.pressure_size, p), tilt),
            swayed(is_.pressure_opacity, p) * (1 - is_.tilt_opacity * lean_of(is_, tilt)), brush_.flow * swayed(is_.pressure_flow, p)};
}

void Stroke::follow(Touch t) {
    run(t.at_ns);
    trail_.follow(t, way_);
    walk(t.at_ns);
    if (const Link tip = trail_.tip(); foot_.at.x == tip.x && foot_.at.y == tip.y) foot_.at = tip;  // it may be held differently now
    const Link hand = trail_.hand();
    if (still_ && (length(minus({hand.x, hand.y}, down_)) * seen_.zoom > 3 || begun_.size() > STILL)) still_ = false;
    // Leaning can make a dot wider but weaker, or smaller. So only a harder press counts, and the lean is that of the start.
    if (!still_ || blends() || hand.pressure <= dot_.pressure) return;
    const Nib n = nib(hand.pressure, dot_.tilt), was = nib(dot_.pressure, dot_.tilt);
    if (n.radius <= was.radius + std::min(0.2f, 0.02f * brush_.size) && n.opacity <= was.opacity + 0.04f && n.flow <= was.flow + 0.04f * brush_.flow) return;
    // As if the pen had pressed that hard from the start.
    trail_.grip();
    wipe();
    way_.swap(begun_);
    begun_.clear();
    for (Link& l : way_) l.pressure = hand.pressure, l.tilt = dot_.tilt;
    foot_.at = {down_.x, down_.y, hand.pressure, dot_.tilt};
    trace_ = {foot_.at};
    touch_down();
    walk(t.at_ns);
}

void Stroke::rest(uint64_t now) { run(now); }

// What happens by itself up to a time, in the order of when it happens: however often this is asked, it is the same.
void Stroke::run(uint64_t until) {
    for (;;) {
        // After a long sleep the airbrush does not make up for all of it.
        if (until > sprays_ns_ + 100 * SPRAY_NS) sprays_ns_ = until - 100 * SPRAY_NS;
        const uint64_t trail = trail_.due(), spray = is_.sprays ? sprays_ns_ : NEVER;
        if (std::min(trail, spray) > until) return;
        if (trail <= spray) {
            trail_.go_on(way_);
            walk(trail);
        } else {
            const Link tip = trail_.tip();
            dab(tip, 0);
            foot_.gone = -far(foot_.at, tip);  // the next one along the way is a gap from here
            sprays_ns_ += SPRAY_NS;
            still_ = false;
        }
    }
}

// How far it is from one place to another, for the gap between dabs. Those of one pixel go by columns or rows, whichever
// are more: so each gets one dab, and a line that slopes is as even as a level one.
double Stroke::far(const Link& a, const Link& b) const {
    const double dx = b.x - a.x, dy = b.y - a.y;
    return foot_.square ? std::max(std::abs(dx), std::abs(dy)) : std::hypot(dx, dy);
}

// Sets dabs along the pieces of the way, a gap apart.
void Stroke::walk(uint64_t now) {
    for (const Link& to : way_) {
        if (step(to)) sprays_ns_ = now + SPRAY_NS;
        if (still_) begun_.push_back(to);
        note(to);
    }
    way_.clear();
}

// Walks one piece of the way. Says whether that left a dab.
bool Stroke::step(const Link& to) {
    const Link from = foot_.at;
    const double len = far(from, to);
    double done = 0;
    bool any = false;
    while (len - done >= std::max(foot_.gap - foot_.gone, 0.0) && len > 0) {
        done += std::max(foot_.gap - foot_.gone, 0.0);
        foot_.gone = 0;
        const double t = done / len;
        const Link l{lerp(from.x, to.x, t), lerp(from.y, to.y, t), lerp(from.pressure, to.pressure, float(t)),
                     lerp(from.tilt, to.tilt, float(t))};
        dab(l, foot_.halvings);
        any = true;
    }
    foot_.gone += len - done;
    foot_.at = to;
    return any;
}

void Cover::set_aside(Patch p) {
    const Patch all = joined(ahead, p);
    if (all == ahead) return;
    settled.resize(AREA);
    auto keep = [&](int x0, int x1, int y) { std::copy(amount.begin() + y * SIDE + x0, amount.begin() + y * SIDE + x1, settled.begin() + y * SIDE + x0); };
    for (int y = all.y0; y < all.y1; y++) {
        // What was set aside already may have been painted on since.
        if (ahead == NOTHING || y < ahead.y0 || y >= ahead.y1) keep(all.x0, all.x1, y);
        else keep(all.x0, ahead.x0, y), keep(ahead.x1, all.x1, y);
    }
    ahead = all;
}

void Cover::put_back() {
    for (int y = ahead.y0; y < ahead.y1; y++) {
        const auto row = settled.begin() + y * SIDE;
        std::copy(row + ahead.x0, row + ahead.x1, amount.begin() + y * SIDE + ahead.x0);
    }
    dirty = std::exchange(ahead, NOTHING);
}

// How much of the way from the smoothed tip to the hand is shown before the tip has gone it. With much smoothing that
// would be a long straight line which swings about, so there the line trails the hand.
double Stroke::ahead() const { return blends() ? 0 : clamp((0.5 - double(brush_.smooth)) / 0.25, 0.0, 1.0); }

Point Stroke::reached() const {
    const Point tip = this->tip();
    return plus(tip, times(minus({trail_.hand().x, trail_.hand().y}, tip), ahead()));
}

// Covers the rest of the way to the hand, as if it let go now. All of this is taken back after the picture, as the hand
// may yet go elsewhere: so the stroke in the end does not depend on it.
void Stroke::run_ahead() {
    if (blends()) return;  // what the finger carries cannot be taken back
    const Foot was = foot_;
    is_ahead_ = true;
    Trail(trail_).run_ahead(ahead(), way_);
    for (const Link& to : way_) step(to);
    way_.clear();
    end();
    is_ahead_ = false;
    foot_ = was;
}

void Stroke::fall_back() {
    for (auto& [k, c] : covers_) {
        if (c.settled.empty()) continue;
        c.put_back();
        spare_.push_back(std::move(c.settled));
        c.settled = {};
    }
}

void Stroke::dab(Link l, int halvings) {
    const Nib n = nib(l.pressure, l.tilt);
    const Tip tip = brush_.size <= 1 && n.radius <= 0.5f && !blends() ? PIXEL : tip_of(n.radius, brush_.hard);
    const double least = blends() || tip.square ? 1 : 0.5;
    foot_.gap = std::max(double(is_.spacing) * 2 * double(n.radius), least);
    foot_.square = tip.square;
    foot_.halvings = 0;
    // Large hard tips would leave bumps along the edge with that. With less flow the dabs show anyway, as in Photoshop.
    if (!blends() && n.flow >= 1)
        for (const double even = 1.2 * std::sqrt(0.8 * double(n.radius) * double(tip.shoulder)); foot_.gap > even && foot_.gap >= 2 * least; foot_.gap /= 2)
            if (!tip.crisp) foot_.halvings++;  // the edge of a solid one would get too thin
    if (n.radius <= 0) return;
    if (blends()) mix({l.x, l.y}, n, tip);
    else lay({l.x, l.y}, n, tip, halvings);
}

void Stroke::lay(Point at, const Nib& n, const Tip& tip, int halvings) {
    if (n.flow <= 0) return;
    // What the last full dab covered needs no more from one that is no stronger.
    const bool past = foot_.filled.radius > 0 && foot_.filled.opacity >= double(n.opacity);
    each_tile(at, double(tip.extent), [&](Cover& c, Patch on, double ox, double oy) {
        const Disc done = past ? Disc{float(foot_.filled.at.x - ox), float(foot_.filled.at.y - oy), float(foot_.filled.radius)} : Disc{};
        const Dab d{float(at.x - ox), float(at.y - oy), tip, n.flow, n.opacity, halvings};
        if (is_ahead_) {
            if (c.settled.empty() && !spare_.empty()) c.settled = std::move(spare_.back()), spare_.pop_back();
            c.set_aside(on);
        }
        if (!lay_dab(c.amount.data(), on, d, done)) return;
        if (is_ahead_) c.dirty = joined(c.dirty, on);
        else c.add(on);
    });
    // Half a pixel inside, so that rounding cannot matter.
    if (n.flow >= 1 && !tip.tiny) foot_.filled = {at, double(tip.core) - 0.5, double(n.opacity)};
}

void Stroke::mix(Point at, const Nib& n, const Tip& tip) {
    const bool first = !finger_;
    if (first) finger_ = finger_of(tip);
    const int64_t side = finger_->side;
    const int64_t x = whole_number<int64_t>(std::round(at.x - double(side) / 2)),
                  y = whole_number<int64_t>(std::round(at.y - double(side) / 2));
    const float strength = clamp(n.opacity * brush_.opacity, 0.0f, 1.0f);
    each_tile(at, double(tip.extent), [&](Cover& c, Patch on, double ox, double oy) {
        rubs_.push_back({c.fine.data(), on, int64_t(ox), int64_t(oy), x, y, strength, first});
        if (!first) c.add(on);
    });
}

// Calls f with each tile that a circle is on, and the box around the circle there.
template <class F> void Stroke::each_tile(Point at, double reach, F f) {
    const double r = reach + 1;
    const int64_t x0 = whole_number<int64_t>(std::floor(at.x - r)), y0 = whole_number<int64_t>(std::floor(at.y - r));
    const int64_t x1 = whole_number<int64_t>(std::ceil(at.x + r)), y1 = whole_number<int64_t>(std::ceil(at.y + r));
    for (int64_t ty = y0 >> 8; ty <= (y1 - 1) >> 8; ty++) for (int64_t tx = x0 >> 8; tx <= (x1 - 1) >> 8; tx++) {
        const int64_t ox = tx * 256, oy = ty * 256;
        const double dx = at.x - clamp(at.x, double(ox), double(ox + 256)), dy = at.y - clamp(at.y, double(oy), double(oy + 256));
        if (dx * dx + dy * dy >= r * r) continue;
        Cover* c = cover({int32_t(tx), int32_t(ty)});
        if (!c) continue;
        Patch on{int(std::max<int64_t>(x0 - ox, 0)), int(std::max<int64_t>(y0 - oy, 0)),
                 int(std::min<int64_t>(x1 - ox, 256)), int(std::min<int64_t>(y1 - oy, 256))};
        f(*c, on, double(ox), double(oy));
    }
}

// nullptr if the stroke cannot do anything to the tile.
Cover* Stroke::cover(Key k) {
    if (auto it = covers_.find(k); it != covers_.end()) {
        if (blends() && !it->second.before.empty()) loaded_ = true;
        return &it->second;
    }
    bool rubs = paint_ == 0;
    if (rubs && keeps_) return nullptr;  // nothing is erased on a locked layer
    Cover c;
    if (area_) c.within = &area_->part(0, k);
    // Paint can be taken up beside the area, and carried into it.
    if (c.within && c.within->much == Stencil::Much::None && !blends()) return nullptr;
    if (const Tile* t = sheet_.tile(0, k)) c.before = t->pixels;
    if (blends()) {
        if (!c.before.empty()) loaded_ = true;
        if (!loaded_) return nullptr;  // it has not come by any paint yet
        c.fine.assign(4 * AREA, 0);
        if (!c.before.empty()) refine(c.fine.data(), c.before, ALL);
    } else {
        if ((rubs || keeps_) && c.before.empty()) return nullptr;
        c.amount.assign(AREA, 0);
    }
    return &covers_.emplace(k, std::move(c)).first->second;
}

// A last dab at the very end of the line, if the one before is not there already.
void Stroke::end() {
    if (!blends() && foot_.gone > 0.25) {
        int halvings = foot_.halvings;
        for (double part = foot_.gap; part > 1.4 * foot_.gone; part /= 2) halvings++;
        dab(foot_.at, halvings);
    }
    foot_.gone = 0;
}

void Stroke::lift() {
    trail_.lift(way_);
    walk(0);
    end();
    const Link tip = trail_.tip();
    if (trace_.back().x != tip.x || trace_.back().y != tip.y) trace_.push_back(tip);
}

void Stroke::show(bool up_to_the_hand) {
    if (finger_) smear(*finger_, rubs_);
    rubs_.clear();
    if (up_to_the_hand) run_ahead();
    const bool soft = brush_.hard < 1 || brush_.flow < 1;
    for (auto& [k, c] : covers_) {
        if (c.dirty == NOTHING) continue;
        if (c.within && c.within->much == Stencil::Much::None) {
            c.dirty = NOTHING;
            continue;
        }
        const uint32_t* const beside = c.within && c.within->much == Stencil::Much::Some ? c.within->pixels.data() : nullptr;
        sheet_.edit(k, [&](uint32_t* px) {
            if (!c.fine.empty()) return coarsen(px, c.fine.data(), c.before, c.dirty, keeps_, beside);
            const Noise noise{uint32_t(k.x) * SIDE, uint32_t(k.y) * SIDE, seed_};
            const Paper paper = is_.paper > 0 ? Paper{grain_.data(), is_.paper} : Paper{};
            blend(px, c.before, c.amount.data(), c.dirty, paint_, brush_.opacity, keeps_, paper, soft ? &noise : nullptr, beside);
        });
        c.dirty = NOTHING;
    }
    fall_back();
}

std::vector<Old> Stroke::finish() {
    show();
    std::vector<Old> old;
    for (auto& [k, c] : covers_) {
        const Tile* t = sheet_.tile(0, k);
        if (c.hit == NOTHING) {
            if (t && c.before.empty()) sheet_.exchange(k, {});  // it was only ever painted ahead
            continue;
        }
        if ((blends() || area_) && t && t->pixels == c.before) continue;  // mixed with its like, or held off
        // A tile that was rubbed clean, or got too little to show, is no tile.
        if (t && is_blank(t->pixels)) sheet_.exchange(k, {});
        if (c.before.empty() && !sheet_.tile(0, k)) continue;
        old.push_back({k, std::move(c.before)});
    }
    return old;
}

// Keeps places of the tip far enough apart that they do not only show how the hand shakes.
void Stroke::note(Link l) {
    if (!trace_.empty()) {
        const double least = std::max(2 / seen_.zoom, double(nib(l.pressure, l.tilt).radius) * 0.08);
        if (std::hypot(l.x - trace_.back().x, l.y - trace_.back().y) < least) return;
    }
    trace_.push_back(l);
}

Way Stroke::way() const {
    Way out;
    float press = 0, tilt = 0;
    for (const Link& l : trace_) {
        out.places.push_back({l.x, l.y});
        press += l.pressure;
        tilt += l.tilt;
    }
    float n = float(trace_.size());
    out.tool = {press / n, tilt / n};
    return out;
}

double Stroke::radius_of(Held h) const { return double(nib(h.pressure, h.tilt).radius); }

// Takes away what the stroke has covered so far. `hit` stays, as the tiles have to be looked at again.
void Stroke::wipe() {
    for (auto& [k, c] : covers_) {
        if (c.fine.empty()) {
            for (int y = c.hit.y0; y < c.hit.y1; y++)
                for (int x = c.hit.x0 & 0xf8; x < ((c.hit.x1 + 7) & ~7); x++) c.amount[size_t(y * SIDE + x)] = 0;
        } else refine(c.fine.data(), c.before, c.hit);
        c.dirty = joined(c.dirty, c.hit);
    }
    foot_.filled = {};
}

void Stroke::redraw(const std::vector<Point>& way, Held h) {
    wipe();
    for (auto& [k, c] : covers_) c.hit = NOTHING;
    foot_.gone = 0;
    finger_.reset();
    rubs_.clear();
    loaded_ = false;
    foot_.at = {way[0].x, way[0].y, h.pressure, h.tilt};
    still_ = false;
    dab(foot_.at, 0);
    for (size_t i = 1; i < way.size(); i++) way_.push_back({way[i].x, way[i].y, h.pressure, h.tilt});
    walk(0);
    end();
    trace_.resize(1);  // the shape tells the way, and this would grow with every pull
    show();
    // Tiles that the stroke is not on any more: where there was none before it, there is none after it.
    std::erase_if(covers_, [&](auto& entry) {
        auto& [k, c] = entry;
        if (c.hit != NOTHING) return false;
        if (c.before.empty()) sheet_.exchange(k, {});
        return true;
    });
}

}  // namespace paint
