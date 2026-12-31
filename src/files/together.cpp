#include "files/together.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace files {

namespace {

using paint::Brush, paint::Entry, paint::Set;
using Kept = paint::Library::Kept;

template <class T> using ById = std::map<std::string, const T*>;
template <class T> const T* find(const ById<T>& in, const std::string& id) {
    const auto it = in.find(id);
    return it == in.end() ? nullptr : it->second;
}

// A library by its ids.
struct Index {
    ById<Entry> brushes;
    ById<Set> sets, place;  // the second one is the set that a brush is in, by the id of the brush
    explicit Index(const Kept& all) {
        for (const Entry& e : all.entries) brushes.emplace(e.id, &e);
        for (const Set& s : all.sets) {
            sets.emplace(s.id, &s);
            for (const std::string& brush : s.brushes) place.emplace(brush, &s);
        }
    }
};

// A brush that is there on both sides. Its recipe and each of its sliders go by themselves.
Entry both(const Entry* before, const Entry& mine, const Entry& theirs) {
    if (!before) return mine;
    Entry out = is_same(*before, mine) ? theirs : mine;
    for (float Brush::*s : {&Brush::size, &Brush::opacity, &Brush::smooth, &Brush::hard, &Brush::flow})
        out.brush.*s = mine.brush.*s == before->brush.*s ? theirs.brush.*s : mine.brush.*s;
    return out;
}

// What is in both, and what is new in one of them.
Ids both(const Ids& before, const Ids& mine, const Ids& theirs) {
    const auto stays = [&](const std::string& id) { return (has(mine, id) && has(theirs, id)) || !has(before, id); };
    return mine == before ? woven(theirs, mine, stays) : woven(mine, theirs, stays);
}

Ids sets_of(const Kept& all) {
    Ids out;
    for (const Set& s : all.sets) out.push_back(s.id);
    return out;
}

}  // namespace

bool has(const Ids& in, const std::string& id) { return std::find(in.begin(), in.end(), id) != in.end(); }

Ids woven(const Ids& first, const Ids& second, const std::function<bool(const std::string&)>& stays) {
    Ids out;
    std::copy_if(first.begin(), first.end(), std::back_inserter(out), stays);
    auto at = out.begin();
    for (const std::string& id : second) {
        if (!stays(id)) continue;
        auto it = std::find(out.begin(), out.end(), id);
        if (it == out.end()) it = out.insert(at, id);
        at = it + 1;
    }
    return out;
}

bool is_same(const Entry& a, const Entry& b) { return *a.brush.make == *b.brush.make && *a.origin == *b.origin; }

Kept together(const Kept& before, const Kept& mine, const Kept& theirs) {
    const Index was(before), here(mine), there(theirs);
    Kept out;
    std::set<std::string> gone;
    // Only one of them has this brush. The other one never had it, or has removed it.
    const auto alone = [&](const Entry& e) {
        if (const Entry* w = find(was.brushes, e.id); w && is_same(*w, e)) gone.insert(e.id);
        else out.entries.push_back(e);
    };
    for (const Entry& e : mine.entries) {
        if (const Entry* t = find(there.brushes, e.id)) out.entries.push_back(both(find(was.brushes, e.id), e, *t));
        else alone(e);
    }
    for (const Entry& e : theirs.entries)
        if (!find(here.brushes, e.id)) alone(e);

    const auto place_of = [&](const std::string& brush) {
        const Set *w = find(was.place, brush), *m = find(here.place, brush), *t = find(there.place, brush);
        const bool moved = m && !(w && w->id == m->id);
        return (moved || !t ? m : t)->id;
    };
    for (const std::string& id : both(sets_of(before), sets_of(mine), sets_of(theirs))) {
        const Set none{}, *w = find(was.sets, id), *m = find(here.sets, id), *t = find(there.sets, id);
        const Set &first = w ? *w : none, &here_now = m ? *m : none, &there_now = t ? *t : none;
        const auto stays = [&](const std::string& brush) { return !gone.contains(brush) && place_of(brush) == id; };
        const bool changed = here_now.brushes != first.brushes;
        Ids brushes = changed ? woven(here_now.brushes, there_now.brushes, stays) : woven(there_now.brushes, here_now.brushes, stays);
        const std::string& name = !m || (t && m->name == first.name) ? there_now.name : here_now.name;
        // What was found has its place now. A set that somebody gave a name is theirs.
        if (id == "found" && name == "Found" && brushes.empty()) continue;
        out.sets.push_back({id, name, std::move(brushes)});
    }
    out.pins = both(before.pins, mine.pins, theirs.pins);
    out.recent = both(before.recent, mine.recent, theirs.recent);
    for (Ids* list : {&out.pins, &out.recent}) std::erase_if(*list, [&](const std::string& id) { return gone.contains(id); });
    if (out.pins.size() > paint::Library::MOST_PINS) out.pins.resize(paint::Library::MOST_PINS);
    if (out.recent.size() > paint::Library::MOST_RECENT) out.recent.resize(paint::Library::MOST_RECENT);
    out.removed = both(before.removed, mine.removed, theirs.removed);
    for (const Entry& e : out.entries) std::erase(out.removed, e.id);  // it was changed in the other one, or came back
    return out;
}

}  // namespace files
