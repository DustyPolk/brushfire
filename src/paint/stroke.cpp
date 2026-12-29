#include "paint/stroke.hpp"

#include <algorithm>
#include <cmath>

#include "paint/numbers.hpp"
#include "paint/smear.hpp"

namespace paint {

namespace {

Node between(Node a, Node b) {
    return {(a.x + b.x) / 2, (a.y + b.y) / 2, (a.radius + b.radius) / 2, (a.strength + b.strength) / 2};
}
Spot local(Node n, double ox, double oy) { return {float(n.x - ox), float(n.y - oy), n.radius, n.strength}; }

}  // namespace

Trail trail_of(bool pen, float smooth) {
    Trail least = pen ? Trail{0.8, 3, 16} : Trail{3, 7, 16};
    double s = clamp(double(smooth), 0.0, 1.0), more = s * std::sqrt(s);
    return {least.px + 117 * more, least.ms + 53 * more, least.rest_ms + 234 * s};
}
float pressure_at(double speed) { return float(1 - 0.72 * smoothstep(0.25, 5, speed)); }

// port: stroke
Stroke::Stroke(Brush b, uint32_t color, bool locked, double zoom, Touch t, const std::vector<float>& grain, Sheet& sheet)
    : brush_(b), feel_(feel_of(b.tool)), keeps_(locked), zoom_(zoom), hand_(t), grain_(grain), sheet_(sheet) {
    paint_ = b.tool == Tool::Eraser ? 0 : color | 0xff000000u;
    pressure_ = t.pressure ? *t.pressure : feel_.even ? feel_.mouse : feel_.mouse * 0.25f;
    tilt_ = t.tilt;
    Link l{t.x, t.y, pressure_, tilt_};
    links_.assign(b.smooth > 0 ? 3 : 1, l);
    trace_ = {l};
    trail_ = trail_of(t.pressure.has_value(), b.smooth);
    at_ns_ = puffed_ns_ = t.at_ns;
    from_ = turn_ = place(l);
}

void Stroke::touch_down() {
    if (dabs()) dab(from_, 0);
    else line(from_, from_);
}

Node Stroke::place(Link l) const {
    float p = clamp(l.pressure, 0.0f, 1.0f);
    float radius = std::max(widened(feel_, brush_.size * 0.5f * (1.0f - feel_.width + feel_.width * p), l.tilt), 0.35f);
    return {l.x, l.y, radius, (1.0f - feel_.strength + feel_.strength * p) * (1.0f - feel_.fades * side_at(l.tilt))};
}

double Stroke::behind() const { return std::hypot(hand_.x - links_.back().x, hand_.y - links_.back().y) * zoom_; }

void Stroke::follow(Touch t) {
    double ms = t.at_ns > at_ns_ ? double(t.at_ns - at_ns_) / 1e6 : 0;
    double far = std::hypot(t.x - hand_.x, t.y - hand_.y) * zoom_, now = std::max(ms, 0.125);
    speed_ += (far / now - speed_) * (1 - std::exp(-now / 25));
    float goal = t.pressure ? *t.pressure
               : feel_.even ? feel_.mouse : feel_.mouse * pressure_at(speed_);
    pressure_ += (goal - pressure_) * float(1 - std::exp(-now / (t.pressure ? 5 : 45)));
    // Tablets are not so sure about the tilt, and it would show in the width.
    tilt_ += (t.tilt - tilt_) * float(1 - std::exp(-now / 40));
    if (far > 0) moved_ = true;
    hand_ = t;
    at_ns_ = std::max(at_ns_, t.at_ns);
    pull(far > 0 ? 1 / (trail_.px / far + trail_.ms / now) : ms / trail_.rest_ms);
    reach();
}

void Stroke::pull(double part) {
    int n = int(links_.size());
    double k = 1 - std::exp(-part * n);
    double kp = n == 1 ? 1 : lerp(1.0, k, smoothstep(2, 12, behind()));  // pressure lags less than place
    Link to{hand_.x, hand_.y, pressure_, tilt_};
    for (Link& l : links_) {
        to = {l.x + (to.x - l.x) * k, l.y + (to.y - l.y) * k,
              l.pressure + (to.pressure - l.pressure) * float(kp), l.tilt + (to.tilt - l.tilt) * float(kp)};
        l = to;
    }
}

void Stroke::reach() {
    Node n = place(links_.back());
    // Places closer together than this only show how the hand shakes.
    double least = std::max(2 / zoom_, double(n.radius) * 0.08);
    if (std::hypot(n.x - turn_.x, n.y - turn_.y) >= least) {
        Node mid = between(turn_, n);
        curve(from_, turn_, mid);
        from_ = mid;
        turn_ = n;
        trace_.push_back(links_.back());
    } else if (hand_.pressure && !dabs() && (n.radius > turn_.radius + 0.2f || n.strength > turn_.strength + 0.04f)) {
        line(n, n);  // a pen pressed harder on the spot
        turn_ = n;
    }
}

void Stroke::rest(uint64_t now) {
    if (now <= at_ns_) return;
    Touch t = hand_;
    t.at_ns = now;
    follow(t);
    if (feel_.piles && now >= puffed_ns_ + 16'000'000) puff(place(links_.back()));
}

void Stroke::lift() {
    // A click of the mouse leaves a full dot.
    if (!moved_ && !hand_.pressure) pressure_ = feel_.mouse;
    // A tip that is far behind goes on as if the hand waited for it here.
    while (links_.size() > 1 && behind() > 0.5) {
        pull(0.05);
        reach();
    }
    links_.back() = {hand_.x, hand_.y, pressure_, tilt_};
    Node n = place(links_.back());
    trace_.push_back(links_.back());
    if (dabs() && !moved_) return;
    Node mid = between(turn_, n);
    curve(from_, turn_, mid);
    curve(mid, between(mid, n), n);
    // Where the ends of a line are in one place, only the first of them shows.
    if (!dabs()) line(n, n);
}

// Leaves a toward c and comes into b from there, in straight pieces that stray at most 0.1 places.
void Stroke::curve(Node a, Node c, Node b) {
    double bend = std::hypot(a.x - 2 * c.x + b.x, a.y - 2 * c.y + b.y);
    double len = std::hypot(c.x - a.x, c.y - a.y) + std::hypot(b.x - c.x, b.y - c.y);
    double piece = std::max(24.0, double(std::max(a.radius, b.radius)) * 2);
    int n = int(clamp(std::ceil(std::max(std::sqrt(bend / (4 * 0.1)), len / piece)), 1.0, 4096.0));
    Node last = a;
    for (int i = 1; i <= n; i++) {
        double t = double(i) / n, u = 1 - t, wa = u * u, wc = 2 * u * t, wb = t * t;
        Node next{a.x * wa + c.x * wc + b.x * wb, a.y * wa + c.y * wc + b.y * wb,
                  a.radius * float(wa) + c.radius * float(wc) + b.radius * float(wb),
                  a.strength * float(wa) + c.strength * float(wc) + b.strength * float(wb)};
        if (dabs()) spray(last, next);
        else line(last, next);
        last = next;
    }
}

void Stroke::line(Node a, Node b) {
    each_tile(a, b, [&](Cover& c, Patch on, double ox, double oy) {
        if (cover_line(c.amount.data(), on, local(a, ox, oy), local(b, ox, oy), feel_.soft, feel_.grain ? grain_.data() : nullptr))
            c.add(on);
    });
}

void Stroke::spray(Node a, Node b) {
    double len = std::hypot(b.x - a.x, b.y - a.y);
    if (len <= 0) return;
    // Dragged paint shows its steps more than sprayed paint.
    double gap = std::max(double(a.radius) * (feel_.blends ? 0.04 : 0.15), 1.0), at = std::max(gap - gone_, 0.0);
    for (; at <= len; at += gap) {
        double t = at / len;
        dab({lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.radius, b.radius, float(t)), lerp(a.strength, b.strength, float(t))}, gap);
    }
    gone_ = len - (at - gap);
}

void Stroke::dab(Node n, double since) {
    if (feel_.blends) mix(n, since);
    else puff(n);
}

void Stroke::puff(Node n) {
    puffed_ns_ = at_ns_;
    each_tile(n, n, [&](Cover& c, Patch on, double ox, double oy) {
        Spot p = local(n, ox, oy);
        p.strength *= 0.075f;
        if (cover_puff(c.amount.data(), on, p)) c.add(on);
    });
}

void Stroke::mix(Node n, double since) {  // `since` is the way from the last dab, 0 for the first
    double size = double(brush_.size), much = double(n.strength) * double(brush_.opacity);
    double far = size * 0.22 * much / (1.02 - much);        // how far paint is dragged
    double keep = since == 0 ? 0 : std::exp(-since / far);  // the first dab only picks up
    double lay = since == 0 ? 0 : std::min(since / (size * 0.15), 1.0);
    int64_t side = int64_t(std::ceil(brush_.size)) + 4;
    if (carried_.empty()) carried_.assign(size_t(4 * side * side), 0);
    int64_t x = std::llround(n.x - double(side) / 2), y = std::llround(n.y - double(side) / 2);
    each_tile(n, n, [&](Cover& c, Patch on, double ox, double oy) {
        smear(c.fine.data(), carried_.data(), on, x - int64_t(ox), y - int64_t(oy), side, local(n, ox, oy), float(keep), float(lay));
        if (lay > 0) c.add(on);
    });
}

template <class F> void Stroke::each_tile(Node a, Node b, F f) {
    double r = double(std::max(a.radius, b.radius)) + 1;
    int64_t x0 = int64_t(std::floor(std::min(a.x, b.x) - r)), y0 = int64_t(std::floor(std::min(a.y, b.y) - r));
    int64_t x1 = int64_t(std::ceil(std::max(a.x, b.x) + r)), y1 = int64_t(std::ceil(std::max(a.y, b.y) + r));
    for (int64_t ty = y0 >> 8; ty <= (y1 - 1) >> 8; ty++) for (int64_t tx = x0 >> 8; tx <= (x1 - 1) >> 8; tx++) {
        Cover* c = cover({int32_t(tx), int32_t(ty)});
        if (!c) continue;
        int64_t ox = tx * 256, oy = ty * 256;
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

void Stroke::show() {
    for (auto& [k, c] : covers_) {
        if (c.dirty == NOTHING) continue;
        sheet_.edit(k, [&](uint32_t* px) {
            if (c.fine.empty()) blend(px, c.before, c.amount.data(), c.dirty, paint_, brush_.opacity, keeps_);
            else coarsen(px, c.fine.data(), c.before, c.dirty, keeps_);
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
        // A tile that was rubbed clean is no tile any more.
        if ((paint_ == 0 || feel_.blends) && t && is_blank(t->pixels)) sheet_.exchange(k, {});
        if (feel_.blends && c.before.empty() && !sheet_.tile(0, k)) continue;
        old.push_back({k, std::move(c.before)});
    }
    return old;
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

double Stroke::reach_of(Held h) const { return double(place({0, 0, h.pressure, h.tilt}).radius); }

void Stroke::redraw(const std::vector<Point>& way, Held h) {
    for (auto& [k, c] : covers_) {
        if (c.fine.empty()) {
            for (int y = c.hit.y0; y < c.hit.y1; y++)
                for (int x = c.hit.x0 & 0xf8; x < ((c.hit.x1 + 7) & ~7); x++) c.amount[size_t(y * SIDE + x)] = 0;
        } else refine(c.fine.data(), c.before, c.hit);
        c.dirty = joined(c.dirty, c.hit);
        c.hit = NOTHING;
    }
    gone_ = 0;
    carried_.clear();
    loaded_ = false;
    Node last = place({way[0].x, way[0].y, h.pressure, h.tilt});
    if (dabs()) dab(last, 0);
    for (size_t i = 1; i < way.size(); i++) {
        Node n = last;
        n.x = way[i].x;
        n.y = way[i].y;
        curve(last, between(last, n), n);
        last = n;
    }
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
