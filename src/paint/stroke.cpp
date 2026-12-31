#include "paint/stroke.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "paint/crew.hpp"
#include "paint/numbers.hpp"
#include "paint/pixels.hpp"
#include "paint/turns.hpp"

namespace paint {

namespace {

// An airbrush that has left no stamp for so long leaves one where it is. So it goes on while it rests, or hardly moves,
// and adds no spots to a line that is drawn faster.
constexpr uint64_t SPRAY_NS = 100'000'000;
constexpr size_t STILL = 1000;    // places after which a pen that only trembles is drawing
constexpr int PILE = 300;         // stamps of a resting airbrush that wait for the end of the stroke
constexpr double MUCH = 1'000'000;  // pixels to go over. With less it takes longer to wake the other threads
constexpr double MUCH_WET = 100'000, MUCH_RUBBED = 30'000;  // the same for a single stamp that has more to do for each of them
// What takes about 10 ms, see `work_of`. So much is laid before the next picture comes, that a move of the hand which is taken after it
// need not wait for it.
constexpr double PORTION = 16'000'000;
constexpr float ROUNDED = 1.5f;     // places by which what a brush carries can be off, as it goes along by whole pixels

Steady steady(const Brush& b, const Seen& seen) {
    const Recipe& r = *b.make;
    return {b.smooth, r.stabilization, r.motion_filtering, r.expression, r.pressure_smoothing, seen.zoom, r.mouse_pressure};
}

// The box around a stamp, on a tile.
Patch box_of(const Stamp& s, Key k) {
    const double r = double(s.extent) + 1, x = s.x - double(k.x) * SIDE, y = s.y - double(k.y) * SIDE;
    auto on = [](double v) { return int(clamp(v, 0.0, double(SIDE))); };
    const Patch box{on(std::floor(x - r)), on(std::floor(y - r)), on(std::ceil(x + r)), on(std::ceil(y + r))};
    return box.x0 < box.x1 && box.y0 < box.y1 ? box : NOTHING;
}

// How far from its middle a stamp has anything to do.
double reach_of(const Stamp& s) { return double(std::max(s.extent, s.takes)) + 1; }

// Calls f with the part of each row of all planes that is in a patch.
template <class Floats, class F> void each_row(Floats& planes, Patch p, F f) {
    for (size_t plane = 0; plane < planes.size(); plane += AREA)
        for (int y = p.y0; y < p.y1; y++) f(planes.begin() + std::ptrdiff_t(plane) + y * SIDE + p.x0);
}

}  // namespace

uint32_t lot_of(const Touch& t) {
    uint64_t h = t.at_ns;
    for (double v : {t.x, t.y}) h = (h ^ uint64_t(whole_number<int64_t>(v * 256))) * 0x9e3779b97f4a7c15u;
    return uint32_t(h >> 32);
}

// port: stroke
Stroke::Stroke(Brush b, Colors colors, bool locked, Seen seen, Touch t, const std::vector<float>& grain, Sheet& sheet, const Stencil* area,
               std::optional<uint32_t> lot)
    : brush_(std::move(b)), colors_(colors), seen_(seen), seed_(lot_of(t)), lot_(lot.value_or(seed_)), trail_(steady(brush_, seen), t),
      down_(trail_.tip()), last_(down_), sprays_ns_(t.at_ns + SPRAY_NS), trace_{down_}, sheet_(sheet), area_(area) {
    const Walker first(brush_, colors, seen, lot_);
    sides_.push_back({first, first.kit()});
    const Recipe& is = first.recipe();
    if (is.second) {
        const Walker other(second_of(brush_), colors, seen, lot_ + SECOND_SEED);
        sides_.push_back({other, other.kit()});
    }
    if (is.sprays) scout_ = first;
    plain_ = first.is_plain();
    planes_ = 1 + (first.has_inks() ? 4 : 0) + (first.has_rim() ? 1 : 0);
    how_ = first.finish();
    how_.opacity = first.smudges() ? 1 : brush_.opacity;  // there it says how strongly each stamp rubs
    how_.keeps = locked;
    if (is.paper > 0) how_.paper = {grain.data(), is.paper};
    const bool fades = is.taper_opacity > 0 || is.fall_off > 0 || is.speed_opacity != 0 || is.opacity_jitter > 0;
    soft_ = !plain_ || brush_.hard < 1 || brush_.flow < 1 || fades;
}

// The way

// Sets the first stamp, or two of an airbrush, as Photoshop does with a click.
void Stroke::touch_down() {
    take({Move::Down, down_}, 0);
    if (scout_) take({Move::Spray, down_}, 0);
    settle();
}

void Stroke::follow(Touch t) {
    run(t.at_ns);
    trail_.follow(t, way_);
    walk(t.at_ns);
    hold(t.at_ns);
    if (!still_) return;
    const Link hand = trail_.hand();
    still_ = length(minus({hand.x, hand.y}, {down_.x, down_.y})) * seen_.zoom <= STAYS && begun_.size() <= STILL;
    if (has_finger()) return;  // what it has rubbed cannot be taken back
    const bool harder = hand.pressure > down_.pressure &&
                        std::any_of(sides_.begin(), sides_.end(), [&](const Side& s) { return s.walker.gets_more(down_, hand.pressure); });
    if (still_ ? !harder : !trail_.makes_up()) return;
    // As if it had been pressed that hard from the start.
    trail_.grip();
    wipe();
    way_.swap(begun_);
    begun_.clear();
    down_.pressure = hand.pressure;
    for (Link& l : way_) l.pressure = down_.pressure, l.tilt = down_.tilt;
    trace_ = {down_};
    touch_down();
    walk(t.at_ns);
}

void Stroke::rest(uint64_t now) { run(now); }

// What happens by itself up to a time, in the order of when it happens: however often this is asked, it is the same.
void Stroke::run(uint64_t until) {
    for (;;) {
        // After a long sleep the airbrush does not make up for all of it.
        if (until > sprays_ns_ + 100 * SPRAY_NS) sprays_ns_ = until - 100 * SPRAY_NS;
        const uint64_t trail = trail_.due(), spray = scout_ ? sprays_ns_ : NEVER;
        if (std::min(trail, spray) > until) return;
        if (trail <= spray) {
            trail_.go_on(way_);
            walk(trail);
            hold(trail);
        } else {
            take({Move::Spray, trail_.tip()}, spray);
            settle();
            sprays_ns_ += SPRAY_NS;
            still_ = false;
        }
    }
}

void Stroke::walk(uint64_t now) {
    for (const Link& to : way_) {
        take({Move::Along, to}, now);
        if (still_) begun_.push_back(to);
        note(to);
    }
    way_.clear();
    settle();
}

// A tip that has not moved may be held differently now.
void Stroke::hold(uint64_t now) {
    const Link tip = trail_.tip();
    if (last_.x != tip.x || last_.y != tip.y) return;
    if (!rest_.empty() && rest_.back().what == Move::Held) rest_.pop_back();
    take({Move::Held, tip}, now);
    settle();
}

// Puts a step in line. The clock of an airbrush only counts while there are no stamps along the way.
void Stroke::take(const Move& s, uint64_t now) {
    rest_.push_back(s);
    if (s.what != Move::Spray) last_ = s.to;
    std::vector<Stamp> nowhere;
    if (scout_ && scout_->go({&s, 1}, 1, nowhere)) sprays_ns_ = now + SPRAY_NS;
}

// Lets the walkers go as far as nothing can change any more. They go together, as the tiles get their stamps together.
void Stroke::settle() {
    same_ = false;
    size_t n = rest_.size();
    for (const Side& s : sides_) n = std::min(n, s.walker.settled(rest_));
    // Each picture lays anew what waits. So an airbrush that rests for long does not hold on to all of it, though its end
    // cannot get thin there any more.
    auto piles = std::count_if(rest_.begin() + std::ptrdiff_t(n), rest_.end(), [](const Move& s) { return s.what == Move::Spray; });
    while (piles > PILE) piles -= rest_[n++].what == Move::Spray;
    for (size_t i = 0; i < sides_.size(); i++) {
        const size_t was = sides_[i].stamps.size();
        sides_[i].walker.go(rest_, n, sides_[i].stamps);
        share(i, was);
    }
    rest_.erase(rest_.begin(), rest_.begin() + std::ptrdiff_t(n));
    if (work_ > PORTION) work_off(false);
}

void Stroke::end() {
    for (size_t i = 0; i < sides_.size(); i++) {
        const size_t was = sides_[i].stamps.size();
        sides_[i].walker.end(rest_, sides_[i].stamps);
        share(i, was);
    }
    rest_.clear();
}

void Stroke::lift() {
    trail_.lift(way_);
    walk(0);
    end();
    const Link tip = trail_.tip();
    if (trace_.back().x != tip.x || trace_.back().y != tip.y) trace_.push_back(tip);
}

Point Stroke::reached() const {
    const Point tip = this->tip();
    return has_finger() ? tip : plus(tip, times(minus({trail_.hand().x, trail_.hand().y}, tip), trail_.ahead()));
}

// Goes the rest of the way to the hand, as if it let go now. All of this is taken back after the picture, as the hand may
// yet go elsewhere: so the stroke in the end does not depend on it.
void Stroke::run_ahead() {
    if (has_finger()) return;  // what it carries cannot be taken back
    std::vector<Move> steps = rest_;
    std::vector<Link> way;
    Trail(trail_).run_ahead(trail_.ahead(), way);
    for (const Link& to : way) steps.push_back({Move::Along, to});
    double work = 0;
    for (size_t i = 0; i < sides_.size(); i++) {
        Side& s = sides_[i];
        Walker(s.walker).end(steps, s.stamps);
        for (size_t n = s.settled; n < s.stamps.size(); n++) work += work_of(i, s.stamps[n]);
    }
    // It is done anew for each picture. When there is already much to do for one, the line ends before it gets to the hand.
    const double left = std::max(2 * PORTION - laid_ - work_, 0.0), part = work > left ? left / work : 1;
    for (size_t i = 0; i < sides_.size(); i++) {
        Side& s = sides_[i];
        s.stamps.resize(s.settled + size_t(part * double(s.stamps.size() - s.settled)));
        share(i, s.settled);
    }
}

// Keeps places of the tip far enough apart that they do not only show how the hand shakes.
void Stroke::note(const Link& l) {
    const double least = std::max(2 / seen_.zoom, double(walker().nib(l.pressure, l.tilt).radius) * 0.08);
    if (std::hypot(l.x - trace_.back().x, l.y - trace_.back().y) >= least) trace_.push_back(l);
}

Way Stroke::way() const {
    Way out;
    float press = 0, tilt = 0, speed = 0;
    Point toward, twist;  // angles have no mean, but ways do
    for (const Link& l : trace_) {
        out.places.push_back({l.x, l.y});
        press += l.pressure;
        tilt += l.tilt;
        speed += l.speed;
        toward = plus(toward, heading(double(l.toward)));
        twist = plus(twist, heading(double(l.twist)));
    }
    const float n = float(trace_.size());
    out.tool = {press / n, tilt / n, float(turns_of(toward)), float(turns_of(twist)), speed / n};
    return out;
}

double Stroke::radius_of(Held h) const { return double(walker().nib(h.pressure, h.tilt).radius); }

// Takes away what the stroke has covered so far. `hit` and `touched` stay, as the tiles have to be looked at again.
void Stroke::wipe() {
    for (auto& [k, c] : covers_) {
        const Patch all{c.touched.x0 & ~7, c.touched.y0, (c.touched.x1 + 7) & ~7, c.touched.y1};
        if (!c.fine.empty()) refine(c.fine.data(), c.before, c.touched);
        for (std::vector<float>* planes : {&c.planes, &c.second})
            each_row(*planes, all, [&](auto row) { std::fill(row, row + (all.x1 - all.x0), 0.0f); });
        c.dirty = joined(c.dirty, c.touched);
        for (std::vector<uint32_t>& stamps : c.waiting) stamps.clear();
    }
    for (Side& s : sides_) s.walker.restart(), s.stamps.clear();
    work_ = 0;
    if (scout_) scout_->restart();
    rest_.clear();
    load_ = {}, holds_ = kept_ = 0;
    for (Carried& c : carried_) c.down = false;  // whatever is in there does not count any more
}

void Stroke::redraw(const std::vector<Point>& way, Held h) {
    wipe();
    for (auto& [k, c] : covers_) c.touched = NOTHING, c.hit = false;
    finger_.reset();
    rubs_.clear();
    loaded_ = false;
    for (const Point& p : way) {
        const Link l{p.x, p.y, h.pressure, h.tilt, h.toward, h.twist, h.speed};
        rest_.push_back({rest_.empty() ? Move::Down : Move::Along, l});
    }
    for (Side& s : sides_) s.later.clear(), s.next = 0, s.walker.end(rest_, s.later);
    rest_.clear();
    behind_ = true;
}

bool Stroke::go_on() {
    for (size_t i = 0; i < sides_.size(); i++)
        for (Side& s = sides_[i]; s.next < s.later.size() && work_ < 2 * PORTION; s.next++) {
            s.stamps.push_back(s.later[s.next]);
            share(i, s.stamps.size() - 1);
        }
    if (std::any_of(sides_.begin(), sides_.end(), [](const Side& s) { return s.next < s.later.size(); })) {
        work_off(false);
        return false;
    }
    for (Side& s : sides_) s.later = {}, s.next = 0;
    behind_ = false;
    show();
    // Tiles that the stroke is not on any more: where there was none before it, there is none after it.
    std::erase_if(covers_, [&](auto& entry) {
        auto& [k, c] = entry;
        if (c.hit) return false;
        if (c.before.empty()) sheet_.exchange(k, {});
        return true;
    });
    return true;
}

// The tiles

// How long it takes to lay a stamp, counted in pixels of a plain round one. This is rough, but it is the same each time.
double Stroke::work_of(size_t side, const Stamp& s) const {
    const double box = 4 * double(s.extent) * double(s.extent);
    return 1000 + box * (blends() || walker().is_wet() ? 8 : sides_[side].kit.tip ? 2 : 1);
}

// Tells the tiles which stamps of a side are on them. The finger goes over them at once.
void Stroke::share(size_t side, size_t from) {
    std::vector<Stamp>& stamps = sides_[side].stamps;
    for (size_t i = from; i < stamps.size(); i++) {
        work_ += work_of(side, stamps[i]);
        if (has_finger()) mix(stamps[i]);
        else each_tile(stamps[i], [&](Cover& c, Key) { c.waiting[side].push_back(uint32_t(i)); });
    }
    if (has_finger()) stamps.clear();
}

void Stroke::mix(const Stamp& s) {
    const bool first = !finger_;
    if (first) finger_ = finger_of(s.round);
    const int64_t side = finger_->side;
    const int64_t x = whole_number<int64_t>(std::round(s.x - double(side) / 2)), y = whole_number<int64_t>(std::round(s.y - double(side) / 2));
    const float strength = clamp(s.opacity * brush_.opacity, 0.0f, 1.0f);
    each_tile(s, [&](Cover& c, Key k) {
        const Patch on = box_of(s, k);
        rubs_.push_back({c.fine.data(), on, int64_t(k.x) * SIDE, int64_t(k.y) * SIDE, x, y, strength, first});
        if (first) return;
        c.dirty = joined(c.dirty, on), c.touched = joined(c.touched, on);
        c.hit = true;
    });
}

// Calls f with each tile that the circle around a stamp is on.
template <class F> void Stroke::each_tile(const Stamp& s, F f) {
    const double r = reach_of(s);
    const int64_t x0 = whole_number<int64_t>(std::floor(s.x - r)), y0 = whole_number<int64_t>(std::floor(s.y - r));
    const int64_t x1 = whole_number<int64_t>(std::ceil(s.x + r)), y1 = whole_number<int64_t>(std::ceil(s.y + r));
    for (int64_t ty = y0 >> 8; ty <= (y1 - 1) >> 8; ty++) for (int64_t tx = x0 >> 8; tx <= (x1 - 1) >> 8; tx++) {
        const double ox = double(tx * 256), oy = double(ty * 256);
        const double dx = s.x - clamp(s.x, ox, ox + 256), dy = s.y - clamp(s.y, oy, oy + 256);
        if (dx * dx + dy * dy >= r * r) continue;
        const Key k{int32_t(tx), int32_t(ty)};
        if (Cover* c = cover(k)) f(*c, k);
    }
}

// nullptr if the stroke cannot do anything to the tile.
Cover* Stroke::cover(Key k) {
    if (auto it = covers_.find(k); it != covers_.end()) {
        if (blends() && !it->second.before.empty()) loaded_ = true;
        return &it->second;
    }
    const bool rubs = walker().recipe().does == Does::Erase;
    if (rubs && how_.keeps) return nullptr;  // nothing is erased on a locked layer
    Cover c;
    if (area_) c.within = &area_->part(0, k);
    // Paint can be taken up beside the area, and carried into it.
    if (c.within && c.within->much == Stencil::Much::None && !blends()) return nullptr;
    if (const Tile* t = sheet_.tile(0, k)) c.before = t->pixels;
    if (blends()) {
        if (!c.before.empty()) loaded_ = true;
        if (!loaded_) return nullptr;  // it has not come by any paint yet
        if (has_finger()) c.fine.assign(4 * AREA, 0);
        if (has_finger() && !c.before.empty()) refine(c.fine.data(), c.before, ALL);
    } else if ((rubs || how_.keeps) && c.before.empty()) return nullptr;
    return &covers_.emplace(k, std::move(c)).first->second;
}

void Stroke::show(bool up_to_the_hand) {
    if (same_ && up_to_the_hand) return;
    same_ = up_to_the_hand;
    for (Side& s : sides_) s.settled = s.stamps.size();
    if (up_to_the_hand) run_ahead();
    work_off(true);
    laid_ = 0;
}

struct Stroke::Job {  // a tile that something happens to for one picture
    Key key;
    Cover* cover;
    uint32_t* to = nullptr;         // its pixels, if they are painted
    std::vector<float> aside = {};  // how it was before it was painted ahead
    Patch ahead = NOTHING;          // and where
};

// Lays all stamps that wait, and paints the tiles that change with that.
void Stroke::work_off(bool paints) {
    if (finger_) smear(*finger_, rubs_);
    rubs_.clear();
    if (!paints) for (Side& s : sides_) s.settled = s.stamps.size();
    if (in_turn()) lay_in_turn(0, sides_[0].settled);
    std::vector<Job> jobs;
    double much = in_turn() || has_finger() ? 0 : work_, largest = 0;  // stamps that go in turn are laid already
    for (const Side& s : sides_) for (const Stamp& stamp : s.stamps) largest = std::max(largest, 4 * double(stamp.extent) * double(stamp.extent));
    for (auto& [k, c] : covers_) {
        const bool shut = c.within && c.within->much == Stencil::Much::None;  // what lies there is only taken up
        if (shut) c.dirty = NOTHING;
        const bool waits = !c.waiting[0].empty(), other_waits = !c.waiting[1].empty();
        if (!waits && !other_waits && (c.dirty == NOTHING || !paints)) continue;
        if (paints && c.dirty != NOTHING) much += double(c.dirty.x1 - c.dirty.x0) * (c.dirty.y1 - c.dirty.y0);
        // What is set aside must have the same planes when it is put back, and a tip that blends takes up paint beside itself, too.
        if ((waits || in_turn()) && c.planes.empty()) c.planes.assign(planes_ * AREA, 0);
        if (other_waits && c.second.empty()) c.second.assign(AREA, 0);
        Job job{k, &c};
        if (!spare_.empty()) job.aside = std::move(spare_.back()), spare_.pop_back();
        // The second brush alone paints nothing.
        if (paints && !shut && !(c.planes.empty() && c.fine.empty())) sheet_.edit(k, [&](uint32_t* to) { job.to = to; });
        jobs.push_back(std::move(job));
    }
    auto each_job = [&](auto f) {
        auto one = [&](size_t i) { f(jobs[i]); };
        // Stamps that go in turn are not laid here. So there is only one time to go over all that is under them.
        if (much > MUCH || (in_turn() && largest > MUCH_WET)) share_out(jobs.size(), one);
        else for (size_t i = 0; i < jobs.size(); i++) one(i);
    };
    if (in_turn()) {
        each_job([&](Job& job) { lay_waiting(job); });
        if (const size_t ahead = sides_[0].settled, all = sides_[0].stamps.size(); ahead < all) {
            const Load kept = load_;
            lay_in_turn(ahead, all);
            load_ = kept, holds_ = kept_;
        }
        each_job([&](Job& job) { paint_tile(job); });
    } else each_job([&](Job& job) { lay_waiting(job), paint_tile(job); });
    for (Job& job : jobs) if (!job.aside.empty()) spare_.push_back(std::move(job.aside));
    for (Side& s : sides_) s.stamps.clear(), s.settled = 0;
    laid_ += std::exchange(work_, 0);
}

// Lays the stamps on a tile, and sets aside what is only painted ahead. This and `paint_tile` only touch what belongs to the tile, as
// other threads are at others. Some stamps have their own order, see `lay_in_turn`.
void Stroke::lay_waiting(Job& job) const {
    Cover& c = *job.cover;
    auto each = [&](bool settled, auto f) {
        for (size_t side = 0; side < sides_.size(); side++)
            for (uint32_t i : c.waiting[side])
                if ((i < sides_[side].settled) == settled) f(side, sides_[side].stamps[i], box_of(sides_[side].stamps[i], job.key));
    };
    each(true, [&](size_t side, const Stamp& s, Patch on) {
        if (!lay(side, s, job.key, c, on)) return;
        c.dirty = joined(c.dirty, on), c.touched = joined(c.touched, on);
        c.hit = true;
    });
    each(false, [&](size_t, const Stamp&, Patch on) { job.ahead = joined(job.ahead, on); });
    if (job.ahead != NOTHING) c.set_aside(job.ahead, job.aside);
    each(false, [&](size_t side, const Stamp& s, Patch on) {
        if (lay(side, s, job.key, c, on)) c.dirty = joined(c.dirty, on);
    });
    for (std::vector<uint32_t>& stamps : c.waiting) stamps.clear();
}

void Stroke::paint_tile(Job& job) const {
    Cover& c = *job.cover;
    if (job.to && c.dirty != NOTHING) color(job.key, c, job.to), c.dirty = job.ahead;
    if (job.ahead != NOTHING) c.put_back(job.ahead, job.aside);
}

// Lays stamps one after the other, as each of them takes up what the ones before have left: those of wet paint, or of a brush that
// blends with its own tip.
void Stroke::lay_in_turn(size_t from, size_t to) {
    Side& side = sides_[0];
    if (walker().smudges()) {
        // What lies beside the tip is taken up as well, for larger stamps that may come. After those ahead of the hand none do.
        float most = from < side.settled ? walker().reach() : 0;
        for (size_t i = to; i-- > from;) most = std::max(side.stamps[i].extent, most), side.stamps[i].takes = most + ROUNDED;
    }
    for (size_t i = from; i < to; i++) walker().smudges() ? rub(i) : soak(i);
}

// Each stamp makes a new square out of the last one. The one that is left when all is settled stays as it is while more is painted ahead.
void Stroke::rub(size_t i) {
    size_t free = 0;
    while (free == holds_ || free == kept_) free++;
    for (size_t n : {holds_, free}) if (carried_[n].side == 0) carried_[n] = carry(walker().reach() + ROUNDED);
    const Stamp& s = sides_[0].stamps[i];
    const Carried& has = carried_[holds_];
    Carried& next = carried_[free];
    change(i, MUCH_RUBBED, [&](Cover& c, const Planes& planes, Patch on, double ox, double oy) {
        smudge(planes, c.before, on, sides_[0].kit, s, has, next, ox, oy);
        return has.down;
    });
    next.at = {s.x, s.y}, next.extent = s.takes, next.down = true;
    holds_ = free;
    if (i < sides_[0].settled) kept_ = free;
}

void Stroke::soak(size_t i) {
    const Kit& kit = sides_[0].kit;
    const Stamp& s = sides_[0].stamps[i];
    const Ink ink = take_up(load_, kit, s, canvas());
    change(i, MUCH_WET, [&](Cover&, const Planes& planes, Patch on, double ox, double oy) { return lay_ink(planes, on, kit, s, ink, ox, oy); });
    if (s.wet.blurs <= 0) return;
    const Afar afar = from_afar(s, canvas());
    change(i, MUCH_WET, [&](Cover&, const Planes& planes, Patch on, double ox, double oy) { return blur(planes, on, kit, s, afar, ox, oy); });
}

// Calls f with each tile that a stamp has to do with, and shares them out if that is more than so many pixels. f says whether it has
// laid anything, which it only does in the box around the stamp.
template <class F> void Stroke::change(size_t i, double many, F f) {
    const Stamp& s = sides_[0].stamps[i];
    std::vector<std::pair<Key, Cover*>> on;
    each_tile(s, [&](Cover& c, Key k) { on.push_back({k, &c}); });
    auto one = [&](size_t n) {
        const auto& [k, c] = on[n];
        const Patch patch = box_of(s, k);
        if (c->planes.empty()) c->planes.assign(planes_ * AREA, 0);
        if (!f(*c, planes_of(*c, 0), patch, double(k.x) * SIDE, double(k.y) * SIDE) || patch == NOTHING) return;
        c->dirty = joined(c->dirty, patch);
        if (i < sides_[0].settled) c->touched = joined(c->touched, patch), c->hit = true;
    };
    if (4 * reach_of(s) * reach_of(s) > many) share_out(on.size(), one);
    else for (size_t n = 0; n < on.size(); n++) one(n);
}

// The canvas with all that the stroke has laid so far, as wet paint takes it up.
Canvas Stroke::canvas() const {
    // Most places are on the same tile as the last one.
    return [this, near = Key{INT32_MIN, 0}, cover = static_cast<const Cover*>(nullptr), bare = static_cast<const Pixels*>(nullptr)](Point p) mutable {
        const int64_t x = whole_number<int64_t>(std::floor(p.x)), y = whole_number<int64_t>(std::floor(p.y));
        if (const Key k{int32_t(x >> 8), int32_t(y >> 8)}; k != near) {
            near = k;
            const auto it = covers_.find(k);
            cover = it == covers_.end() ? nullptr : &it->second;
            const Tile* const t = cover ? nullptr : sheet_.tile(0, k);
            bare = cover ? &cover->before : t ? &t->pixels : nullptr;
        }
        const size_t at = size_t((y & 255) * SIDE + (x & 255));
        const uint32_t was = bare && !bare->empty() ? (*bare)[at] : 0;
        Rgba out{channel(was, 0), channel(was, 8), channel(was, 16), channel(was, 24) / 255};
        if (!cover || cover->planes.empty()) return out;
        // As in `finish`: what lies beside the selected area stays as it was, and a locked layer keeps its alpha.
        const float part = cover->within && cover->within->much == Stencil::Much::Some ? 1 - channel(cover->within->pixels[at], 24) / 255 : 1;
        const float* const laid = cover->planes.data() + at;
        const float solid = laid[4 * AREA], left = 1 - part * (how_.keeps ? solid : laid[0]), scaled = how_.keeps ? out[3] * part : part;
        for (size_t i = 0; i < 3; i++) out[i] = out[i] * left + laid[(i + 1) * AREA] * scaled;
        if (!how_.keeps) out[3] = out[3] * left + solid * part;
        return out;
    };
}

bool Stroke::lay(size_t side, const Stamp& s, Key k, Cover& c, Patch on) const {
    if (side == 0 && in_turn()) return false;
    const double ox = double(k.x) * SIDE, oy = double(k.y) * SIDE;
    if (!plain_ || s.halvings < 0) return lay_stamp(planes_of(c, side), on, sides_[side].kit, s, ox, oy);
    const Disc done{float(s.done.x - ox), float(s.done.y - oy), float(s.done.radius)};
    return lay_dab(c.planes.data(), on, {float(s.x - ox), float(s.y - oy), s.round, s.flow, s.opacity, s.halvings}, done);
}

Planes Stroke::planes_of(Cover& c, size_t side) const {
    if (side == 1) return {c.second.data()};
    float* const at = c.planes.data();
    return {at, walker().has_inks() ? at + AREA : nullptr, walker().has_rim() ? at + (planes_ - 1) * AREA : nullptr};
}

void Stroke::color(Key k, Cover& c, uint32_t* to) const {
    const uint32_t* const beside = c.within && c.within->much == Stencil::Much::Some ? c.within->pixels.data() : nullptr;
    if (!c.fine.empty()) return coarsen(to, c.fine.data(), c.before, c.dirty, how_.keeps, beside);
    const Noise noise{uint32_t(k.x) * SIDE, uint32_t(k.y) * SIDE, seed_};
    if (plain_)
        return blend(to, c.before, c.planes.data(), c.dirty, how_.paint, how_.opacity, how_.keeps, how_.paper, soft_ ? &noise : nullptr, beside);
    Finish how = how_;
    how.noise = &noise;
    if (how.grain) {
        const Copies::Level& all = how.grain->levels[0];
        const double u = double(k.x) * SIDE * double(how.lies.xx), v = double(k.y) * SIDE * double(how.lies.yy);
        how.grain_x = u - std::floor(u / all.w) * all.w, how.grain_y = v - std::floor(v / all.h) * all.h;
    }
    static const std::vector<float> none(AREA, 0);
    const float* const second = sides_.size() == 1 ? nullptr : c.second.empty() ? none.data() : c.second.data();
    paint::finish(to, c.before, planes_of(c, 0), second, c.dirty, how, beside);
}

void Cover::set_aside(Patch p, std::vector<float>& to) const {
    to.clear();
    for (const std::vector<float>* all : {&planes, &second}) each_row(*all, p, [&](auto row) { to.insert(to.end(), row, row + (p.x1 - p.x0)); });
}

void Cover::put_back(Patch p, const std::vector<float>& from) {
    auto next = from.begin();
    for (std::vector<float>* all : {&planes, &second})
        each_row(*all, p, [&](auto row) { std::copy(next, next + (p.x1 - p.x0), row), next += p.x1 - p.x0; });
}

std::vector<Old> Stroke::finish() {
    while (behind_) go_on();
    show();
    std::vector<Old> old;
    for (auto& [k, c] : covers_) {
        const Tile* t = sheet_.tile(0, k);
        if (!c.hit) {
            if (t && c.before.empty()) sheet_.exchange(k, {});  // it was only ever painted ahead
            continue;
        }
        if ((blends() || area_ || !plain_) && t && t->pixels == c.before) continue;  // mixed with its like, or held off
        // A tile that was rubbed clean, or got too little to show, is no tile.
        if (t && is_blank(t->pixels)) sheet_.exchange(k, {});
        if (c.before.empty() && !sheet_.tile(0, k)) continue;
        old.push_back({k, std::move(c.before)});
    }
    return old;
}

}  // namespace paint
