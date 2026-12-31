// The library, where the user keeps, finds and sorts brushes.
#include <algorithm>
#include <cmath>

#include "app/app.hpp"

namespace app {

using namespace paint;

namespace {

constexpr double ENDS = 12;  // units at the ends of a list where the rows begin to go by while something is dragged
constexpr const char* TO_GET_BACK = " can be brought back until the app is closed.";

// A name in a message. Nobody could read a message with one that goes on and on.
std::string quoted(const std::string& name) {
    constexpr size_t MOST = 48;
    size_t end = 0;
    while (end < name.size() && end < MOST) end = right_of(name, end);
    return "“" + name.substr(0, end) + (end < name.size() ? "…”" : "”");
}

template <class T>
size_t place_in(const std::vector<T>& all, const T& one) { return size_t(std::find(all.begin(), all.end(), one) - all.begin()); }

// How many rows are above the ones in sight, so that this row is in sight as well.
double revealed(size_t first, size_t in_sight, size_t row) {
    return std::clamp(double(first), std::max(double(row) - double(in_sight) + 1, 0.0), double(row));
}

}  // namespace

// What there is to see

std::vector<std::string> App::brush_rows() const {
    std::vector<std::string> out = library.pins();
    if (!library.is_pinned(in_hand)) out.push_back(in_hand);
    return out;
}

std::vector<Previews::Want> App::strokes_in_sight() const {
    std::vector<Previews::Want> out;
    if (frame(Panel::Brushes))
        for (const std::string& id : brush_rows()) out.push_back({library.find(id)->brush.make, SAMPLE_W, TOOL_H, scale});
    if (frame(Panel::Library)) {
        const Stock s = stock();
        const std::vector<std::string> all = shown_brushes();
        for (size_t i = s.first; i < s.first + s.in_sight(); i++) out.push_back({library.find(all[i])->brush.make, s.w - GROUPS_W, SAMPLE_H, scale});
    }
    return out;
}

std::vector<Group> App::groups() const {
    std::vector<Group> out{{Group::Pinned}, {Group::Recent}};
    for (const Set& s : library.sets()) out.push_back({Group::Set, s.id});
    return out;
}

const Set* App::open_set() const {
    return browse.search.text.empty() && browse.group.kind == Group::Set ? library.set(browse.group.set) : nullptr;
}

std::vector<std::string> App::shown_brushes() const {
    if (!browse.search.text.empty()) return library.search(browse.search.text);
    if (browse.group.kind == Group::Pinned) return library.pins();
    if (browse.group.kind == Group::Recent) return library.recent();
    const Set* s = open_set();
    return s ? s->brushes : std::vector<std::string>{};
}

const Entry* App::marked_brush() const {
    const std::vector<std::string> all = shown_brushes();
    return place_in(all, in_hand) < all.size() ? library.find(in_hand) : nullptr;
}

Stock App::stock() const {
    Stock s;
    s.w = std::clamp(std::min(w - 2 * GAP, browse.wide), LEAST_LIBRARY_W, LIBRARY_W);
    s.rows = 1;
    s.rows = size_t(std::clamp((h - GAP - place_of(Panel::Library).y - (s.h() - ENTRY_H)) / ENTRY_H, 2.0, 8.0));
    s.groups = FIXED_GROUPS + library.sets().size();
    s.brushes = shown_brushes().size();
    s.first_group = std::min(size_t(std::round(browse.group_scroll)), s.groups - std::min(s.groups, 2 * s.rows));
    s.first = std::min(size_t(std::round(browse.scroll)), s.brushes - std::min(s.brushes, s.rows));
    s.searches = !browse.search.text.empty();
    s.has_gone = library.removed_last().has_value();
    s.lacks_some = library.missing() > 0;
    return s;
}

bool App::can(Act act) const {
    switch (act) {
        case Act::Change:
        case Act::Copy:
        case Act::SendBrush:
        case Act::Pin:
        case Act::NameBrush:
        case Act::DeleteBrush: return marked_brush() != nullptr;
        case Act::NameSet:
        case Act::DeleteSet: return open_set() != nullptr;
        case Act::SendSet: return open_set() && !open_set()->brushes.empty();
        default: return true;
    }
}

// Opening and closing

// Beside the panels on the right side of the window.
void App::put_library() {
    double right = w;
    for (Panel p : {Panel::Brushes, Panel::Colors, Panel::Layers, Panel::Refs})
        if (place_of(p).open && place_of(p).x > w / 2) right = std::min(right, place_of(p).x);
    browse.wide = right - 2 * GAP;
    Place& at = place_of(Panel::Library);
    at = kept_in(Panel::Library, {std::max(right - GAP - stock().w, GAP), BAR_H + GAP, at.open});
}

// The brush in the hand is in sight.
void App::open_library() {
    end_naming(true);
    place_of(Panel::Library).open = true;
    if (!browse.moved) put_library();
    show_brush(in_hand);
}

void App::close_library() {
    end_naming(true);
    place_of(Panel::Library).open = false;
    browse.search = {};
    // Now there is room for another column, and none has to be kept for a brush that was only tried out.
    if (library.is_pinned(in_hand)) extra_ = false;
    if (tidy_) arrange();
    point();
}

void App::show_library(Library other) {
    end_naming(false);
    library = std::move(other);
    browse.group = {};
    browse.search = {};
    browse.group_scroll = browse.scroll = 0;
    // Whoever begins wants to paint, and most likely with what there was in the hand last.
    std::string id;
    auto paints = [&](const std::string& s) { return library.find(s)->brush.make->does == Does::Paint; };
    for (const std::vector<std::string>* some : {&library.pins(), &library.recent()})
        if (const auto it = std::find_if(some->begin(), some->end(), paints); it != some->end()) id = *it;
    former_ = painter_ = eraser_ = {};
    borrowed.reset();
    in_hand = id;
    mend();
    browse.group.set = library.set_of(in_hand)->id;
    pins_ = library.pins().size();
    extra_ = !library.is_pinned(in_hand);
    if (tidy_) arrange();
    point();
}

// The hand keeps its brush, and the panel stays as it is.
void App::renew_library(Library other) {
    other.remember(library);
    library = std::move(other);
    mend();
    point();
}

void App::open_group(const Group& g) {
    if (g == browse.group && browse.search.text.empty()) return;
    browse.group = g;
    browse.search = {};
    browse.scroll = 0;
    const Stock s = stock();
    if (const size_t row = place_in(groups(), g); row < s.groups) browse.group_scroll = revealed(s.first_group, s.groups_in_sight(), row);
    point();
}

// Gets the row of a brush into sight: where it is already, or else in its set.
void App::show_brush(const std::string& id) {
    std::vector<std::string> all = shown_brushes();
    if (place_in(all, id) == all.size()) {
        open_group({Group::Set, library.set_of(id)->id});
        all = shown_brushes();
    }
    const Stock s = stock();
    browse.scroll = revealed(s.first, s.in_sight(), place_in(all, id));
    point();
}

// The brush in the hand or the set that is open may be gone.
void App::mend() {
    if (browse.group.kind == Group::Set && !library.set(browse.group.set)) browse.group.set = library.sets().front().id;
    if (library.find(in_hand)) return;
    const std::vector<std::string> all = shown_brushes();
    for (const Set& s : library.sets())
        if (!all.empty() || !s.brushes.empty()) return take(all.empty() ? s.brushes.front() : all.front());
}

// The hand

// Whether this is the second press on the same thing, a moment after the first one. A third one counts as the first again.
bool App::pressed_again(const std::string& what, const Hand& hand) {
    if (pressed_ && pressed_->first == what && hand.at_ns < pressed_->second + TWICE_NS) {
        pressed_.reset();
        return true;
    }
    pressed_ = {what, hand.at_ns};
    return false;
}

void App::press_library(Spot spot, const Hand& hand) {
    if (spot.what == What::Search) {
        browse.types = Browse::Types::Search;
        browse.search = Line::of(browse.search.text);
    } else if (spot.what == What::Group) {
        const Group g = groups()[spot.n];
        open_group(g);
        if (g.kind != Group::Set) return;
        hold_ = Moving{g.set, true, hand.x, hand.y, false};
        if (!pressed_again(g.set, hand)) return;
        hold_ = Nothing{};
        name_it(Browse::Types::SetName);
    } else if (spot.what == What::Entry) {
        const std::string id = shown_brushes()[spot.n];
        take(id);
        hold_ = Moving{id, false, hand.x, hand.y, false};
        if (!pressed_again(id, hand)) return;
        hold_ = Nothing{};
        change_brush(id);
    } else if (pressed_again("button " + std::to_string(spot.n), hand)) {
        // Whoever presses twice out of habit wants to delete one brush, and not the next one as well.
        hold_ = Nothing{};
    }
}

// Where the hand would put what it drags.
std::optional<Goal> App::goal() const {
    const Moving* m = std::get_if<Moving>(&hold_);
    const auto f = frame(Panel::Library);
    if (!m || !m->goes || !f || !pointer || !f->has(pointer->x / scale, pointer->y / scale)) return {};
    if (m->is_set ? !library.set(m->id) : !library.find(m->id)) return {};
    const Stock s = stock();
    const double x = pointer->x / scale - f->x, y = pointer->y / scale - f->y - LISTS_Y;
    // The gap between two rows that is the nearest one.
    auto gap = [&](double high, size_t first, size_t rows) { return first + size_t(std::clamp(std::round(y / high), 0.0, double(rows))); };
    if (m->is_set) return Goal{Goal::BeforeGroup, std::max(gap(GROUP_H, s.first_group, s.groups_in_sight()), FIXED_GROUPS)};
    if (x >= GROUPS_W) {
        const bool sorts = open_set() || (browse.group.kind == Group::Pinned && browse.search.text.empty());
        return sorts ? std::optional(Goal{Goal::BeforeBrush, gap(ENTRY_H, s.first, s.in_sight())}) : std::nullopt;
    }
    if (y < 0 || y >= double(s.groups_in_sight()) * GROUP_H) return {};
    const size_t n = s.first_group + size_t(y / GROUP_H);
    const Group g = groups()[n];
    const bool takes = g.kind == Group::Set ? library.set_of(m->id)->id != g.set : g.kind == Group::Pinned && !library.is_pinned(m->id);
    return takes ? std::optional(Goal{Goal::OnGroup, n}) : std::nullopt;
}

std::string App::dragged() const {
    const Moving* m = std::get_if<Moving>(&hold_);
    if (!m || !m->goes) return {};
    if (m->is_set) return library.set(m->id) ? library.set(m->id)->name : "";
    return library.find(m->id) ? library.find(m->id)->brush.make->name : "";
}

// What was dragged goes to where it was let go.
void App::sort_in(const Moving& m, const Goal& g) {
    // It is taken out before it is put in, so what comes after it moves up.
    auto to = [&](size_t from) { return g.n > from ? g.n - 1 : g.n; };
    if (g.kind == Goal::BeforeGroup) {
        const size_t from = place_in(groups(), {Group::Set, m.id});
        return library.move_set(m.id, to(from) - FIXED_GROUPS);
    }
    if (g.kind == Goal::BeforeBrush) {
        const size_t at = to(place_in(shown_brushes(), m.id));
        if (const Set* s = open_set()) library.move(m.id, s->id, at);
        else library.move_pin(m.id, at);
        return;
    }
    const Group goal = groups()[g.n];
    if (goal.kind == Group::Pinned) return pin(m.id, true);
    const Set& s = *library.set(goal.set);
    library.move(m.id, s.id, s.brushes.size());
    say("Moved " + quoted(library.find(m.id)->brush.make->name) + " to " + quoted(s.name));
}

// Which way the list under the pointer has to go because something is dragged to its end. 0 if it can stay.
double App::list_passes() const {
    const Moving* m = std::get_if<Moving>(&hold_);
    const auto f = frame(Panel::Library);
    if (!m || !m->goes || !f || !pointer || !f->has(pointer->x / scale, pointer->y / scale)) return 0;
    const Stock s = stock();
    const bool left = over_groups();
    const double y = pointer->y / scale - f->y;
    if (y < LISTS_Y + ENDS && (left ? s.first_group : s.first) > 0) return -1;
    return y > s.foot() - ENDS && (left ? s.first_group + s.groups_in_sight() < s.groups : s.first + s.in_sight() < s.brushes) ? 1 : 0;
}

bool App::over_groups() const {
    const Moving* m = std::get_if<Moving>(&hold_);
    const auto f = frame(Panel::Library);
    return (m && m->is_set) || (f && pointer && pointer->x / scale - f->x < GROUPS_W);
}

// Moves the rows of one of the two lists up by some rows, or down.
void App::scroll_library(bool left, double rows) {
    const Stock s = stock();
    double& at = left ? browse.group_scroll : browse.scroll;
    at = std::clamp(at + rows, 0.0, double(left ? s.groups - s.groups_in_sight() : s.brushes - s.in_sight()));
    point();
}

// Moves the bar beside one of the lists so that its middle is at a place on the panel.
void App::slide_library(Spot bar, double y) {
    const Stock s = stock();
    const bool left = bar.what == What::GroupBar;
    const double all = double(left ? s.groups : s.brushes), seen = double(left ? s.groups_in_sight() : s.in_sight());
    const double first = (y - LISTS_Y) / (s.foot() - LISTS_Y) * all - seen / 2;
    scroll_library(left, first - (left ? browse.group_scroll : browse.scroll));
}

// Names and the search

Line& App::typed() { return browse.types == Browse::Types::Search ? browse.search : line; }

// Another search begins with the first brush that it finds.
void App::has_typed() {
    if (browse.types == Browse::Types::Search) browse.scroll = 0;
    point();
}

void App::name_it(Browse::Types what) {
    const bool is_set = what == Browse::Types::SetName;
    if (is_set ? !open_set() : !marked_brush()) return;
    browse.types = what;
    browse.named = is_set ? open_set()->id : in_hand;
    line = Line::of(is_set ? open_set()->name : brush().make->name);
}

// The first one that was found goes into the hand.
void App::take_found() {
    if (browse.types != Browse::Types::Search || browse.search.text.empty()) return;
    if (const std::vector<std::string> found = shown_brushes(); !found.empty()) take(found.front());
}

void App::end_typing(bool keep) {
    const Browse::Types was = std::exchange(browse.types, Browse::Types::Nothing);
    const std::string name = trimmed(line.text);
    if (was == Browse::Types::Search && !keep) browse.search = {};
    if (!keep || name.empty()) return;
    if (was == Browse::Types::BrushName) library.rename(browse.named, name);
    if (was == Browse::Types::SetName) library.rename_set(browse.named, name);
}

// The buttons

void App::act(Act what) {
    if (!can(what)) return;
    const Set* const set = open_set();
    switch (what) {
        case Act::Change: change_brush(in_hand); break;
        case Act::Copy:
            take(library.copy(in_hand));
            show_brush(in_hand);
            break;
        case Act::SendBrush: send({in_hand, false}); break;
        case Act::Pin: pin(in_hand, !library.is_pinned(in_hand)); break;
        case Act::NameBrush: name_it(Browse::Types::BrushName); break;
        case Act::DeleteBrush: delete_brush(in_hand); break;
        case Act::NameSet: name_it(Browse::Types::SetName); break;
        case Act::SendSet: send({set->id, true}); break;
        case Act::DeleteSet: delete_set(set->id); break;
        case Act::NewBrush: make_brush(set ? set->id : library.set_of(in_hand)->id); break;
        case Act::NewSet:
            open_group({Group::Set, library.add_set(free_set_name("New set"), 0)});
            name_it(Browse::Types::SetName);
            break;
        case Act::Import: wish = Wish::ImportBrushes; break;
        case Act::EndSearch:
            browse.search = {};
            browse.scroll = 0;
            break;
        case Act::BringBack: bring_back_brushes(); break;
        case Act::BringShipped: {
            const size_t n = library.bring_back_shipped();
            say(n == 1 ? "Brought back 1 brush of the app" : "Brought back " + std::to_string(n) + " brushes of the app");
            break;
        }
    }
}

void App::send(Parcel what) {
    parcel = std::move(what);
    wish = Wish::ExportBrushes;
}

std::string App::free_set_name(std::string name) const {
    auto taken = [&] { return std::any_of(library.sets().begin(), library.sets().end(), [&](const Set& s) { return s.name == name; }); };
    while (taken()) name = next_name(name);
    return name;
}

void App::pin(const std::string& id, bool on) {
    const std::string name = quoted(library.find(id)->brush.make->name);
    if (!library.pin(id, on)) return say("Nine brushes are pinned already. Take one of them off the Brush panel first.");
    if (!on) return say(name + " is no longer on the Brush panel");
    say(name + " is on the Brush panel now, and on the key " + std::to_string(library.pins().size()));
}

// The next brush in the list goes into the hand.
void App::delete_brush(const std::string& id) {
    const std::string name = quoted(library.find(id)->brush.make->name);
    const std::vector<std::string> all = shown_brushes();
    const size_t at = place_in(all, id);
    if (!library.remove(id)) return say("This is the only brush there is, so it stays");
    if (at + 1 < all.size()) take(all[at + 1]);
    else if (at > 0) take(all[at - 1]);
    mend();
    say("Deleted " + name + ". It" + TO_GET_BACK);
}

void App::delete_set(const std::string& id) {
    const Set was = *library.set(id);
    const size_t at = place_in(library.sets(), was);
    if (!library.remove_set(id)) return say("There are no other brushes than the ones in " + quoted(was.name) + ", so it stays");
    const std::vector<Set>& sets = library.sets();
    open_group({Group::Set, sets[std::min(at, sets.size() - 1)].id});
    mend();
    const size_t n = was.brushes.size();
    const std::string all = n == 0 ? ". It" : n == 1 ? " and the brush in it. Both" : " and the " + std::to_string(n) + " brushes in it. All of them";
    say("Deleted " + quoted(was.name) + all + TO_GET_BACK);
}

// What was deleted last is shown again, and a brush goes back into the hand.
void App::bring_back_brushes() {
    const std::optional<std::string> name = library.removed_last();
    if (!name) return;
    const std::vector<Set> before = library.sets();
    library.bring_back();
    for (const Set& s : library.sets()) {
        const auto was = std::find_if(before.begin(), before.end(), [&](const Set& b) { return b.id == s.id; });
        const auto back = std::find_if(s.brushes.begin(), s.brushes.end(), [&](const std::string& id) {
            return was == before.end() || place_in(was->brushes, id) == was->brushes.size();
        });
        if (was != before.end() && back == s.brushes.end()) continue;
        open_group({Group::Set, s.id});
        if (back != s.brushes.end()) {
            take(*back);
            show_brush(*back);
        }
        break;
    }
    say("Brought back " + quoted(*name));
}

}  // namespace app
