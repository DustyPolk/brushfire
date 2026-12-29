#include "paint/stroke.hpp"

#include <algorithm>
#include <cmath>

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

}  // namespace

// port: stroke
Stroke::Stroke(Brush b, uint32_t color, bool locked, double zoom, Touch t, const std::vector<float>& grain, Sheet& sheet)
    : brush_(b), feel_(feel_of(b.tool)), keeps_(locked), zoom_(zoom), seed_(seed_of(t)), trail_(b.smooth, t), at_(trail_.tip()),
      down_{t.x, t.y}, sprays_ns_(t.at_ns + SPRAY_NS), grain_(grain), sheet_(sheet) {
    paint_ = b.tool == Tool::Eraser ? 0 : color | 0xff000000u;
    trace_ = {at_};
}

// Sets the first dab, or two of an airbrush, as Photoshop does with a click.
void Stroke::touch_down() {
    gone_ = 0;
    dab(at_, 0);
    if (feel_.builds) dab(at_, 0);
    dot_ = {at_.pressure, at_.tilt};
}

Stroke::Nib Stroke::nib(float pressure, float tilt) const {
    const float p = clamp(pressure, 0.0f, 1.0f);
    auto from = [p](float least) { return least + (1 - least) * p; };
    return {widened(feel_, brush_.size * 0.5f * from(feel_.least_width), tilt),
            from(feel_.least_opacity) * (1 - feel_.fades * side_at(tilt)), brush_.flow * from(feel_.least_flow)};
}

void Stroke::follow(Touch t) {
    run(t.at_ns);
    trail_.follow(t, way_);
    walk(t.at_ns);
    if (const Link tip = trail_.tip(); at_.x == tip.x && at_.y == tip.y) at_ = tip;  // it may be held differently now
    const Link hand = trail_.hand();
    if (still_ && (length(minus({hand.x, hand.y}, down_)) * zoom_ > 3 || begun_.size() > STILL)) still_ = false;
    // Leaning can make a dot wider but weaker, or smaller. So only a harder press counts, and the lean is that of the start.
    if (!still_ || feel_.blends || hand.pressure <= dot_.pressure) return;
    const Nib n = nib(hand.pressure, dot_.tilt), was = nib(dot_.pressure, dot_.tilt);
    if (n.radius <= was.radius + std::min(0.2f, 0.02f * brush_.size) && n.opacity <= was.opacity + 0.04f && n.flow <= was.flow + 0.04f * brush_.flow) return;
    // As if the pen had pressed that hard from the start.
    trail_.grip();
    wipe();
    way_.swap(begun_);
    begun_.clear();
    for (Link& l : way_) l.pressure = hand.pressure, l.tilt = dot_.tilt;
    at_ = {down_.x, down_.y, hand.pressure, dot_.tilt};
    trace_ = {at_};
    touch_down();
    walk(t.at_ns);
}

void Stroke::rest(uint64_t now) { run(now); }

// What happens by itself up to a time, in the order of when it happens: however often this is asked, it is the same.
void Stroke::run(uint64_t until) {
    for (;;) {
        // After a long sleep the airbrush does not make up for all of it.
        if (until > sprays_ns_ + 100 * SPRAY_NS) sprays_ns_ = until - 100 * SPRAY_NS;
        const uint64_t trail = trail_.due(), spray = feel_.builds ? sprays_ns_ : NEVER;
        if (std::min(trail, spray) > until) return;
        if (trail <= spray) {
            trail_.go_on(way_);
            walk(trail);
        } else {
            const Link tip = trail_.tip();
            dab(tip, 0);
            gone_ = -far(at_, tip);  // the next one along the way is a gap from here
            sprays_ns_ += SPRAY_NS;
            still_ = false;
        }
    }
}

// How far it is from one place to another, for the gap between dabs. Those of one pixel go by columns or rows, whichever
// are more: so each gets one dab, and a line that slopes is as even as a level one.
double Stroke::far(const Link& a, const Link& b) const {
    const double dx = b.x - a.x, dy = b.y - a.y;
    return square_ ? std::max(std::abs(dx), std::abs(dy)) : std::hypot(dx, dy);
}

// Sets dabs along the pieces of the way, a gap apart.
void Stroke::walk(uint64_t now) {
    for (const Link& to : way_) {
        const Link from = at_;
        const double len = far(from, to);
        double done = 0;
        while (len - done >= std::max(gap_ - gone_, 0.0) && len > 0) {
            done += std::max(gap_ - gone_, 0.0);
            gone_ = 0;
            const double t = done / len;
            const Link l{lerp(from.x, to.x, t), lerp(from.y, to.y, t), lerp(from.pressure, to.pressure, float(t)),
                         lerp(from.tilt, to.tilt, float(t))};
            dab(l, halvings_);
            sprays_ns_ = now + SPRAY_NS;
        }
        gone_ += len - done;
        at_ = to;
        if (still_) begun_.push_back(to);
        note(to);
    }
    way_.clear();
}

void Stroke::dab(Link l, int halvings) {
    const Nib n = nib(l.pressure, l.tilt);
    const Tip tip = brush_.size <= 1 && n.radius <= 0.5f && !feel_.blends ? PIXEL : tip_of(n.radius, brush_.hard);
    const double least = feel_.blends || tip.square ? 1 : 0.5;
    gap_ = std::max(double(feel_.gap) * 2 * double(n.radius), least);
    square_ = tip.square;
    halvings_ = 0;
    // Large hard tips would leave bumps along the edge with that. With less flow the dabs show anyway, as in Photoshop.
    if (!feel_.blends && n.flow >= 1)
        for (const double even = 1.2 * std::sqrt(0.8 * double(n.radius) * double(tip.shoulder)); gap_ > even && gap_ >= 2 * least; gap_ /= 2)
            if (!tip.crisp) halvings_++;  // the edge of a solid one would get too thin
    if (n.radius <= 0) return;
    if (feel_.blends) mix({l.x, l.y}, n, tip);
    else lay({l.x, l.y}, n, tip, halvings);
}

void Stroke::lay(Point at, const Nib& n, const Tip& tip, int halvings) {
    if (n.flow <= 0) return;
    // What the last full dab covered needs no more from one that is no stronger.
    const bool past = filled_.radius > 0 && filled_.opacity >= double(n.opacity);
    each_tile(at, double(tip.extent), [&](Cover& c, Patch on, double ox, double oy) {
        const Disc done = past ? Disc{float(filled_.at.x - ox), float(filled_.at.y - oy), float(filled_.radius)} : Disc{};
        const Dab d{float(at.x - ox), float(at.y - oy), tip, n.flow, n.opacity, halvings};
        if (lay_dab(c.amount.data(), on, d, done)) c.add(on);
    });
    // Half a pixel inside, so that rounding cannot matter.
    if (n.flow >= 1 && !tip.tiny) filled_ = {at, double(tip.core) - 0.5, double(n.opacity)};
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
    if (auto it = covers_.find(k); it != covers_.end()) return &it->second;
    bool rubs = paint_ == 0;
    if (rubs && keeps_) return nullptr;  // nothing is erased on a locked layer
    Cover c;
    if (const Tile* t = sheet_.tile(0, k)) c.before = t->pixels;
    if (feel_.blends) {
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
    if (!feel_.blends && gone_ > 0.25) {
        int halvings = halvings_;
        for (double part = gap_; part > 1.4 * gone_; part /= 2) halvings++;
        dab(at_, halvings);
    }
    gone_ = 0;
}

void Stroke::lift() {
    trail_.lift(way_);
    walk(0);
    end();
    const Link tip = trail_.tip();
    if (trace_.back().x != tip.x || trace_.back().y != tip.y) trace_.push_back(tip);
}

void Stroke::show() {
    if (finger_) smear(*finger_, rubs_);
    rubs_.clear();
    const bool soft = brush_.hard < 1 || brush_.flow < 1;
    for (auto& [k, c] : covers_) {
        if (c.dirty == NOTHING) continue;
        sheet_.edit(k, [&](uint32_t* px) {
            if (!c.fine.empty()) return coarsen(px, c.fine.data(), c.before, c.dirty, keeps_);
            const Noise noise{uint32_t(k.x) * SIDE, uint32_t(k.y) * SIDE, seed_};
            const Paper paper = feel_.grain > 0 ? Paper{grain_.data(), feel_.grain} : Paper{};
            blend(px, c.before, c.amount.data(), c.dirty, paint_, brush_.opacity, keeps_, paper, soft ? &noise : nullptr);
        });
        c.dirty = NOTHING;
    }
}

std::vector<Old> Stroke::finish() {
    show();
    std::vector<Old> old;
    for (auto& [k, c] : covers_) {
        if (c.hit == NOTHING) continue;
        const Tile* t = sheet_.tile(0, k);
        if (feel_.blends && t && t->pixels == c.before) continue;  // mixed with its like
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
        const double least = std::max(2 / zoom_, double(nib(l.pressure, l.tilt).radius) * 0.08);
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
    filled_ = {};
}

void Stroke::redraw(const std::vector<Point>& way, Held h) {
    wipe();
    for (auto& [k, c] : covers_) c.hit = NOTHING;
    gone_ = 0;
    finger_.reset();
    rubs_.clear();
    loaded_ = false;
    at_ = {way[0].x, way[0].y, h.pressure, h.tilt};
    still_ = false;
    dab(at_, 0);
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
