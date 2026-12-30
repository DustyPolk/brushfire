#include "paint/library.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <utility>

namespace paint {

namespace {

using Ids = std::vector<std::string>;

// Letters beyond ASCII stay as they are.
std::string lower(std::string_view text) {
    std::string out(text);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return out;
}
std::string id_of(std::string_view name) {
    std::string out;
    for (char c : lower(name)) {
        const bool fits = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (fits) out += c;
        else if (!out.empty() && out.back() != '-') out += '-';
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out;
}
void drop(Ids& from, std::string_view id) { std::erase(from, id); }
bool has(const Ids& in, std::string_view id) { return std::find(in.begin(), in.end(), id) != in.end(); }
void put(Ids& to, std::string id, size_t at) { to.insert(to.begin() + long(std::min(at, to.size())), std::move(id)); }

// The sliders of a brush whose recipe is another one now. They stay, unless they begin elsewhere now or cannot stand there.
Brush adapted(Brush b, const Make& make) {
    const Recipe &was = *b.make, &is = *make;
    if (is.size != was.size) b.size = is.size;
    if (is.opacity != was.opacity) b.opacity = is.opacity;
    if (is.smooth != was.smooth) b.smooth = is.smooth;
    if (is.hard != was.hard) b.hard = is.hard;
    if (is.flow != was.flow) b.flow = is.flow;
    b.size = std::max(std::min(b.size, is.most_size), is.least_size);
    b.opacity = std::max(std::min(b.opacity, is.most_opacity), is.least_opacity);
    b.make = make;
    return b;
}
Make named(const Make& make, const std::string& name) {
    Recipe r = *make;
    r.name = name;
    return std::make_shared<const Recipe>(std::move(r));
}

}  // namespace

Library::Library(std::vector<Shipped> shipped, size_t pins) : shipped_(std::move(shipped)) {
    for (const Shipped& s : shipped_) ship(s);
    for (size_t i = 0; i < std::min({pins, shipped_.size(), MOST_PINS}); i++) pins_.push_back(shipped_[i].id);
}

const Set* Library::set(std::string_view id) const {
    const auto it = std::find_if(sets_.begin(), sets_.end(), [&](const Set& s) { return s.id == id; });
    return it == sets_.end() ? nullptr : &*it;
}
Set* Library::open_set(std::string_view id) { return const_cast<Set*>(set(id)); }
const Set* Library::set_of(std::string_view brush) const {
    const auto it = std::find_if(sets_.begin(), sets_.end(), [&](const Set& s) { return has(s.brushes, brush); });
    return it == sets_.end() ? nullptr : &*it;
}
const Entry* Library::find(std::string_view id) const {
    const auto it = entries_.find(id);
    return it == entries_.end() ? nullptr : &it->second;
}

std::vector<std::string> Library::search(std::string_view words) const {
    Ids wanted;
    for (std::string word; char c : lower(words) + " ") {
        if (c != ' ') word += c;
        else if (!word.empty()) wanted.push_back(std::exchange(word, {}));
    }
    Ids out;
    for (const Set& s : sets_) {
        for (const std::string& id : s.brushes) {
            const std::string in = lower(find(id)->brush.make->name) + "\n" + lower(s.name);
            if (std::all_of(wanted.begin(), wanted.end(), [&](const std::string& w) { return in.find(w) != std::string::npos; })) out.push_back(id);
        }
    }
    return out;
}

bool Library::is_pinned(std::string_view id) const { return has(pins_, id); }

bool Library::pin(std::string_view id, bool on) {
    if (!find(id) || is_pinned(id) == on) return true;
    if (on && pins_.size() >= MOST_PINS) return false;
    if (on) pins_.emplace_back(id);
    else drop(pins_, id);
    state_++;
    return true;
}

void Library::move_pin(std::string_view id, size_t to) {
    if (!is_pinned(id)) return;
    const std::string moved(id);
    drop(pins_, moved);
    put(pins_, moved, to);
    state_++;
}

void Library::use(std::string_view id) {
    if (!find(id) || (!recent_.empty() && recent_.front() == id)) return;
    const std::string used(id);
    drop(recent_, used);
    put(recent_, used, 0);
    if (recent_.size() > MOST_RECENT) recent_.pop_back();
    state_++;
}

std::string Library::fresh_id(const std::string& kind) {
    for (;;) {
        const std::string id = kind + "-" + std::to_string(next_++);
        if (!find(id) && !set(id)) return id;
    }
}

void Library::ship(const Shipped& s) {
    entries_.insert_or_assign(s.id, Entry{s.id, fresh(s.make), s.make, true});
    const std::string id = id_of(s.set);
    if (!set(id)) sets_.push_back({id, s.set});
    open_set(id)->brushes.push_back(s.id);
}

std::string Library::add(const Recipe& recipe, std::string_view set, std::optional<size_t> at) {
    const Make make = std::make_shared<const Recipe>(recipe);
    const std::string id = fresh_id("brush");
    entries_.insert_or_assign(id, Entry{id, fresh(make), make, false});
    if (sets_.empty()) add_set("My brushes");
    Set* to = open_set(set);
    if (!to) to = &sets_.front();
    put(to->brushes, id, at.value_or(to->brushes.size()));
    state_++;
    return id;
}

std::string Library::copy(std::string_view id) {
    const Entry* from = find(id);
    if (!from) return {};
    const Entry was = *from;
    const Set* in = set_of(id);
    // The next number that no brush in the set has yet.
    std::string name = next_name(was.brush.make->name);
    auto taken = [&] { return std::any_of(in->brushes.begin(), in->brushes.end(), [&](const std::string& b) { return find(b)->brush.make->name == name; }); };
    while (taken()) name = next_name(name);
    Recipe recipe = *was.brush.make;
    recipe.name = name;
    const size_t at = size_t(std::find(in->brushes.begin(), in->brushes.end(), id) - in->brushes.begin()) + 1;
    const std::string out = add(recipe, in->id, at);
    Entry& e = entries_.find(out)->second;
    const Make make = e.brush.make;
    e.brush = was.brush;
    e.brush.make = make;
    return out;
}

void Library::change(std::string_view id, const Recipe& recipe) {
    const auto it = entries_.find(id);
    if (it == entries_.end()) return;
    Entry& e = it->second;
    e.brush = adapted(e.brush, std::make_shared<const Recipe>(recipe));
    if (e.origin->name != recipe.name) e.origin = named(e.origin, recipe.name);  // a name is no change that is to be reset
    state_++;
}

void Library::reset(std::string_view id) {
    const auto it = entries_.find(id);
    if (it == entries_.end()) return;
    it->second.brush = fresh(it->second.origin);
    state_++;
}

void Library::set_origin(std::string_view id) {
    const auto it = entries_.find(id);
    if (it == entries_.end()) return;
    it->second.origin = it->second.brush.make;
    state_++;
}

void Library::rename(std::string_view id, const std::string& name) {
    const auto it = entries_.find(id);
    if (it == entries_.end() || name.empty()) return;
    Entry& e = it->second;
    const bool changed = e.is_changed();
    e.brush.make = named(e.brush.make, name);
    e.origin = changed ? named(e.origin, name) : e.brush.make;
    state_++;
}

// Takes a brush out of all lists but its set.
void Library::forget(std::string_view id) {
    drop(pins_, id);
    drop(recent_, id);
    const auto it = entries_.find(id);
    if (it->second.built_in) removed_.emplace(id);
    entries_.erase(it);
}

bool Library::remove(std::string_view id) {
    const Entry* e = find(id);
    if (!e) return true;
    if (count() == 1) return false;
    Set* in = open_set(set_of(id)->id);
    const auto at = std::find(in->brushes.begin(), in->brushes.end(), id);
    gone_.push_back({{}, size_t(at - in->brushes.begin()), {*e}, in->id, pins_});
    in->brushes.erase(at);
    forget(gone_.back().entries[0].id);
    state_++;
    return true;
}

bool Library::remove_set(std::string_view id) {
    const Set* s = set(id);
    if (!s) return true;
    if (count() == s->brushes.size()) return false;
    Gone g{*s, size_t(s - sets_.data()), {}, {}, pins_};
    for (const std::string& b : g.set->brushes) g.entries.push_back(*find(b));
    sets_.erase(sets_.begin() + long(g.at));
    for (const Entry& e : g.entries) forget(e.id);
    gone_.push_back(std::move(g));
    state_++;
    return true;
}

std::optional<std::string> Library::removed_last() const {
    if (gone_.empty()) return {};
    const Gone& g = gone_.back();
    return g.set ? g.set->name : g.entries[0].brush.make->name;
}

bool Library::bring_back() {
    if (gone_.empty()) return false;
    Gone g = std::move(gone_.back());
    gone_.pop_back();
    if (g.set && !set(g.set->id)) sets_.insert(sets_.begin() + long(std::min(g.at, sets_.size())), Set{g.set->id, g.set->name});
    for (Entry& e : g.entries) {
        const auto pin = std::find(g.pins.begin(), g.pins.end(), e.id);
        // One that came with the app may be there again the way it came. This one lies beside it then.
        if (find(e.id)) e.id = fresh_id("brush"), e.built_in = false;
        Set* to = open_set(g.set ? g.set->id : g.from);
        if (!to) to = &sets_.front();
        put(to->brushes, e.id, g.set ? to->brushes.size() : g.at);
        // To its place among the pinned ones, if there is still room.
        if (pin != g.pins.end() && pins_.size() < MOST_PINS) put(pins_, e.id, size_t(pin - g.pins.begin()));
        removed_.erase(e.id);
        entries_.insert_or_assign(e.id, e);
    }
    state_++;
    return true;
}

size_t Library::missing() const {
    return size_t(std::count_if(shipped_.begin(), shipped_.end(), [&](const Shipped& s) { return !find(s.id); }));
}

size_t Library::bring_back_shipped() {
    size_t n = 0;
    for (const Shipped& s : shipped_) {
        if (find(s.id)) continue;
        ship(s);
        n++;
    }
    removed_.clear();
    // What is there again just as it was removed needs no other way back.
    std::erase_if(gone_, [&](Gone& g) {
        const size_t some = std::erase_if(g.entries, [&](const Entry& e) { return find(e.id) && *find(e.id)->brush.make == *e.brush.make; });
        return some > 0 && g.entries.empty();
    });
    if (n > 0) state_++;
    return n;
}

void Library::move(std::string_view id, std::string_view set, size_t to) {
    const Set* from = set_of(id);
    Set* goal = open_set(set);
    if (!from || !goal) return;
    const std::string moved(id);
    drop(open_set(from->id)->brushes, moved);
    put(goal->brushes, moved, to);
    state_++;
}

Brush* Library::sliders(std::string_view id) {
    const auto it = entries_.find(id);
    return it == entries_.end() ? nullptr : &it->second.brush;
}

std::string Library::add_set(const std::string& name, std::optional<size_t> at) {
    const std::string id = fresh_id("set");
    sets_.insert(sets_.begin() + long(std::min(at.value_or(sets_.size()), sets_.size())), Set{id, name});
    state_++;
    return id;
}

void Library::rename_set(std::string_view id, const std::string& name) {
    Set* s = open_set(id);
    if (!s || name.empty()) return;
    s->name = name;
    state_++;
}

void Library::move_set(std::string_view id, size_t to) {
    const Set* s = set(id);
    if (!s) return;
    const Set moved = *s;
    sets_.erase(sets_.begin() + (s - sets_.data()));
    sets_.insert(sets_.begin() + long(std::min(to, sets_.size())), moved);
    state_++;
}

uint64_t Library::state() const {
    // Sliders are moved from outside.
    uint64_t h = state_;
    for (const auto& [id, e] : entries_)
        for (float v : {e.brush.size, e.brush.opacity, e.brush.smooth, e.brush.hard, e.brush.flow}) h = (h ^ std::bit_cast<uint32_t>(v)) * 0x100000001b3u;
    return h;
}

Library::Kept Library::kept() const {
    Kept k;
    for (const Set& s : sets_)
        for (const std::string& id : s.brushes) k.entries.push_back(*find(id));
    k.sets = sets_;
    k.pins = pins_;
    k.recent = recent_;
    k.removed.assign(removed_.begin(), removed_.end());
    return k;
}

Library Library::of(Kept kept, std::vector<Shipped> shipped) {
    Library l;
    l.shipped_ = std::move(shipped);
    for (Entry& e : kept.entries) {
        if (e.id.empty() || !e.brush.make) continue;
        if (!e.origin) e.origin = e.brush.make;
        const auto is_it = [&](const Shipped& s) { return s.id == e.id; };
        e.built_in = std::any_of(l.shipped_.begin(), l.shipped_.end(), is_it);
        e.brush = adapted(e.brush, e.brush.make);
        const std::string id = e.id;
        l.entries_.insert_or_assign(id, std::move(e));
    }
    Ids placed;
    auto known_once = [&](Ids& ids, Ids& seen) {
        std::erase_if(ids, [&](const std::string& id) {
            if (!l.find(id) || has(seen, id)) return true;
            seen.push_back(id);
            return false;
        });
    };
    for (Set& s : kept.sets) {
        if (s.id.empty() || l.set(s.id)) continue;
        known_once(s.brushes, placed);
        l.sets_.push_back(std::move(s));
    }
    Set found{"found", "Found"};
    for (const auto& [id, e] : l.entries_)
        if (!has(placed, id)) found.brushes.push_back(id);
    if (!found.brushes.empty()) {
        if (Set* s = l.open_set(found.id)) s->brushes.insert(s->brushes.end(), found.brushes.begin(), found.brushes.end());
        else l.sets_.push_back(std::move(found));
    }
    for (std::string& id : kept.removed) l.removed_.insert(std::move(id));
    for (const Shipped& s : l.shipped_)
        if (!l.find(s.id) && !l.removed_.contains(s.id)) l.ship(s);
    if (l.entries_.empty()) l.bring_back_shipped();
    Ids pinned, used;
    known_once(kept.pins, pinned);
    known_once(kept.recent, used);
    l.pins_ = std::move(kept.pins);
    l.recent_ = std::move(kept.recent);
    if (l.pins_.size() > MOST_PINS) l.pins_.resize(MOST_PINS);
    if (l.recent_.size() > MOST_RECENT) l.recent_.resize(MOST_RECENT);
    return l;
}

}  // namespace paint
