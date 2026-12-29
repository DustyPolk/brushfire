#include "paint/history.hpp"

#include <utility>

#include "paint/places.hpp"

namespace paint {

namespace {

template <class... F> struct Cases : F... { using F::operator()...; };
template <class... F> Cases(F...) -> Cases<F...>;

// Whether two changes set the same thing of the same layer or image, one that a hand goes on with.
bool alike(const Change& a, const Change& b) {
    if (a.index() != b.index()) return false;
    return std::visit(Cases{
        [&](const OpacityWas& c) { return c.layer == std::get<OpacityWas>(b).layer; },
        [&](const PlaceWas& c) { return c.layer == std::get<PlaceWas>(b).layer; },
        [&](const RefPoseWas& c) { return c.id == std::get<RefPoseWas>(b).id; },
        [&](const RefOpacityWas& c) { return c.id == std::get<RefOpacityWas>(b).id; },
        [](const auto&) { return false; },
    }, a);
}

// Swaps the value of one thing in a row with the one from before.
template <class T, class C, class V> std::optional<Change> swapped(std::vector<T>& all, uint64_t id, C c, V T::*value) {
    auto i = place_of(all, id);
    if (!i) return {};
    std::swap(all[*i].*value, c.was);
    return Change{std::move(c)};
}

// Takes back one change, and gives the change that leads the other way.
std::optional<Change> turned(std::vector<Layer>& layers, std::vector<Reference>& refs, Change change) {
    using Out = std::optional<Change>;
    return std::visit(Cases{
        [&](TilesWere& c) -> Out {
            auto i = place_of(layers, c.layer);
            if (!i) return {};
            for (Old& t : c.tiles) t.pixels = layers[*i].sheet.exchange(t.key, std::move(t.pixels));
            return Change{std::move(c)};
        },
        [&](OpacityWas& c) -> Out { return swapped(layers, c.layer, c, &Layer::opacity); },
        [&](MixWas& c) -> Out { return swapped(layers, c.layer, c, &Layer::mix); },
        [&](ClipWas& c) -> Out { return swapped(layers, c.layer, c, &Layer::clipped); },
        [&](NameWas& c) -> Out { return swapped(layers, c.layer, std::move(c), &Layer::name); },
        [&](PlaceWas& c) -> Out {
            auto i = place_of(layers, c.layer);
            if (!i) return {};
            shift(layers, *i, c.was);
            return Change{PlaceWas{c.layer, *i}};
        },
        [&](Added& c) -> Out {
            auto i = place_of(layers, c.layer);
            if (!i) return {};
            return Change{Removed{take_out(layers, *i), *i}};
        },
        [&](Removed& c) -> Out {
            uint64_t id = c.layer.id;
            put(layers, c.was, std::move(c.layer));
            return Change{Added{id}};
        },
        [&](RefAdded& c) -> Out {
            auto i = place_of(refs, c.id);
            if (!i) return {};
            return Change{RefRemoved{take_out(refs, *i), *i}};
        },
        [&](RefRemoved& c) -> Out {
            uint64_t id = c.reference.id;
            put(refs, c.was, std::move(c.reference));
            return Change{RefAdded{id}};
        },
        [&](RefPoseWas& c) -> Out { return swapped(refs, c.id, c, &Reference::pose); },
        [&](RefOpacityWas& c) -> Out { return swapped(refs, c.id, c, &Reference::opacity); },
        [&](RefAboveWas& c) -> Out { return swapped(refs, c.id, c, &Reference::above); },
    }, change);
}

// Goes over a step to its other side, and gives the step that leads back.
Step turn(std::vector<Layer>& layers, std::vector<Reference>& refs, Step s, uint64_t state) {
    std::vector<Change> other;
    // The last change goes first, and so is the last one again on the way back.
    for (auto c = s.changes.rbegin(); c != s.changes.rend(); ++c)
        if (auto o = turned(layers, refs, std::move(*c))) other.push_back(std::move(*o));
    return {std::move(other), state, s.before, s.after};
}

}  // namespace

uint64_t Step::weight() const {
    uint64_t n = 0;
    for (const Change& c : changes)
        std::visit(Cases{
            [&](const TilesWere& t) { for (const Old& o : t.tiles) n += o.pixels.empty() ? 0 : 1; },
            [&](const Removed& r) { n += r.layer.sheet.weight(); },
            [&](const RefRemoved& r) { n += r.reference.weight(); },
            [](const auto&) {},
        }, c);
    return n;
}

void History::add(std::vector<Change> changes, uint64_t before, uint64_t after) {
    open_ = false;
    aside_.clear();
    push(std::move(changes), before, after);
    trim();
}

void History::push(std::vector<Change> changes, uint64_t before, uint64_t after) {
    changes_++;
    forth_.clear();
    back_.push_back({std::move(changes), state_, before, after});
    kept_ += back_.back().weight();
    state_ = ++last_;
}

// The last step can always be undone, however big it is.
void History::trim() {
    while (kept_ > MOST && back_.size() > 1) {
        kept_ -= back_.front().weight();
        back_.pop_front();
    }
}

void History::go_on(Change c, uint64_t chosen, const std::vector<Layer>& layers, const std::vector<Reference>& refs) {
    if (open_ && !back_.empty() && back_.back().changes.size() == 1 && alike(back_.back().changes[0], c)) {
        changes_++;
        return;
    }
    close(layers, refs);
    std::vector<Change> one;
    one.push_back(std::move(c));
    aside_ = std::exchange(forth_, {});
    push(std::move(one), chosen, chosen);
    open_ = true;
}

void History::close(const std::vector<Layer>& layers, const std::vector<Reference>& refs) {
    if (!open_) return;
    open_ = false;
    if (back_.empty()) return;
    if (!is_as_before(layers, refs)) {
        aside_.clear();
        return trim();
    }
    state_ = back_.back().state;
    back_.pop_back();
    forth_ = std::exchange(aside_, {});
}

bool History::can_redo(const std::vector<Layer>& layers, const std::vector<Reference>& refs) const {
    return !forth_.empty() || (open_ && !aside_.empty() && !back_.empty() && is_as_before(layers, refs));
}

bool History::is_as_before(const std::vector<Layer>& layers, const std::vector<Reference>& refs) const {
    bool same = false;
    for (const Change& c : back_.back().changes)
        std::visit(Cases{
            [&](const OpacityWas& o) { if (auto i = place_of(layers, o.layer)) same = layers[*i].opacity == o.was; },
            [&](const PlaceWas& p) { same = place_of(layers, p.layer) == p.was; },
            [&](const RefPoseWas& p) { if (auto i = place_of(refs, p.id)) same = refs[*i].pose == p.was; },
            [&](const RefOpacityWas& o) { if (auto i = place_of(refs, o.id)) same = refs[*i].opacity == o.was; },
            [](const auto&) {},
        }, c);
    return same;
}

std::optional<uint64_t> History::undo(std::vector<Layer>& layers, std::vector<Reference>& refs) {
    if (back_.empty()) return {};
    Step s = std::move(back_.back());
    back_.pop_back();
    changes_++;
    kept_ -= s.weight();
    uint64_t to = s.state, chosen = s.before;
    forth_.push_back(turn(layers, refs, std::move(s), state_));
    state_ = to;
    return chosen;
}

std::optional<uint64_t> History::redo(std::vector<Layer>& layers, std::vector<Reference>& refs) {
    if (forth_.empty()) return {};
    Step s = std::move(forth_.back());
    forth_.pop_back();
    changes_++;
    uint64_t to = s.state, chosen = s.after;
    back_.push_back(turn(layers, refs, std::move(s), state_));
    kept_ += back_.back().weight();
    state_ = to;
    return chosen;
}

std::vector<Old> History::lift_last(std::vector<Layer>& layers) {
    std::vector<Old> out;
    if (back_.empty()) return out;
    for (const Change& c : back_.back().changes) {
        const auto* t = std::get_if<TilesWere>(&c);
        if (!t) continue;
        auto i = place_of(layers, t->layer);
        if (!i) continue;
        for (const Old& o : t->tiles) out.push_back({o.key, layers[*i].sheet.exchange(o.key, o.pixels)});
    }
    return out;
}

}  // namespace paint
