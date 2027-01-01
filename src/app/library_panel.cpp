#include "app/library_panel.hpp"

#include <algorithm>

#include "app/app.hpp"
#include "app/features.hpp"
#include "look/icons.hpp"

namespace app {

using look::Board;
using look::Font;
using look::Ink;
namespace icons = look::icons;

namespace {

constexpr double SIDE = 8;                         // from the sides of the panel to what is on it
constexpr double BUTTONS_H = 34, HINTS_H = 24;     // the two rows below the lists
constexpr double ICON_W = 26, ICON_STEP = 30;
constexpr double SHIPPED_W = 176;                  // of the button that brings back the brushes of the app
constexpr size_t BRUSH_ACTS = 6, SET_ACTS = 3;
constexpr uint32_t MARK = 0x9c9cf4;                // where something goes that is dragged

constexpr Act BRUSH_BUTTONS[] = {Act::Change, Act::Copy, Act::SendBrush, Act::Pin, Act::NameBrush, Act::DeleteBrush};
constexpr Act SET_BUTTONS[] = {Act::NameSet, Act::SendSet, Act::DeleteSet};

// "1 brush", "2 brushes", "3 sets".
std::string many(size_t n, const std::string& what) { return std::to_string(n) + " " + what + (n == 1 ? "" : what.back() == 'h' ? "es" : "s"); }

const char* icon_of(Act a) {
    switch (a) {
        case Act::Change: return icons::SLIDERS;
        case Act::Copy: return icons::COPY;
        case Act::SendBrush:
        case Act::SendSet: return icons::SEND;
        case Act::Pin: return icons::PIN;
        case Act::NameBrush:
        case Act::NameSet: return icons::RENAME;
        case Act::DeleteBrush:
        case Act::DeleteSet: return icons::BIN;
        default: return icons::CROSS;
    }
}

// What a button does, in words. The user finds them below the lists while the pointer is on it.
std::string hint_for(const App& a, Act act) {
    const paint::Entry* const brush = a.marked_brush();
    const paint::Set* const set = a.open_set();
    const std::string brush_name = brush ? quoted(brush->brush.make->name) : "", set_name = set ? quoted(set->name) : "";
    if (!a.can(act)) {
        if (act == Act::SendSet && set) return "There is no brush in " + set_name + " that could be exported";
        return act == Act::NameSet || act == Act::SendSet || act == Act::DeleteSet ? "Choose a set on the left first" : "Click a brush first";
    }
    switch (act) {
        case Act::Change: return "Change " + brush_name + " in the studio (Ctrl+B)";
        case Act::Copy: return "Make a copy of " + brush_name;
        case Act::SendBrush: return "Export " + brush_name + " to a file";
        case Act::Pin:
            if (a.library.is_pinned(brush->id)) return "Take " + brush_name + " off the Brush panel";
            return "Pin " + brush_name + " to the Brush panel";
        case Act::NameBrush: return "Give " + brush_name + " another name";
        case Act::DeleteBrush: return "Delete " + brush_name;
        case Act::NameSet: return "Give " + set_name + " another name";
        case Act::SendSet: return "Export all of " + set_name + " to a file";
        case Act::DeleteSet: {
            const size_t n = set->brushes.size();
            return "Delete " + set_name + (n == 0 ? "" : n == 1 ? " and the brush in it" : " and the " + many(n, "brush") + " in it");
        }
        case Act::NewBrush: return "Make a new brush" + (set ? " in " + set_name : "");
        case Act::NewSet: return "Make a new set to sort brushes into";
        case Act::Import: return "Import brushes from files";
        case Act::EndSearch: return "Show all brushes again";
        case Act::BringBack: return "Bring back what was deleted last: " + quoted(a.library.removed_last().value_or(""));
        case Act::BringShipped: {
            const size_t n = a.library.missing();
            return "Bring back " + many(n, "brush") + " that came with the app and " + (n == 1 ? "is" : "are") + " gone";
        }
    }
    return {};
}

// What becomes of a brush or a set if the hand lets go of it now.
std::string hint_for(const App& a, const std::string& dragged) {
    const std::optional<Goal> goal = a.goal();
    const std::string name = quoted(dragged);
    if (!goal) return "Drag " + name + " to another place in a list, or onto a set";
    if (goal->kind != Goal::OnGroup) return "Let go to put " + name + " there";
    const Group g = a.groups()[goal->n];
    if (g.kind != Group::Set) return "Let go to pin " + name + " to the Brush panel";
    return "Let go to move " + name + " to " + quoted(a.library.set(g.set)->name);
}

std::string hint_of(const App& a) {
    const bool searches = !a.browse.search.text.empty();
    const size_t found = searches ? a.stock().brushes : 0;
    const char* const next = found > 0 && a.browse.types == Browse::Types::Search ? ". Enter takes the first one." : "";
    const std::string finds = "Found " + many(found, "brush") + next;
    if (const std::string dragged = a.dragged(); !dragged.empty()) return hint_for(a, dragged);
    if (const std::optional<Spot> hover = on(a, Panel::Library)) {
        switch (hover->what) {
            case What::Act: return hint_for(a, Act(hover->n));
            case What::Search: return searches ? finds : "Find brushes by their names, or by the name of their set";
            case What::Close: return "Close the library (Shift+B)";
            case What::Entry: {
                std::string note = a.library.find(a.shown_brushes()[hover->n])->brush.make->note;
                if (note.empty()) return "Click to take, twice to change, drag to move";
                // A note from a file may have more than one line, and there is only one here.
                std::replace(note.begin(), note.end(), '\n', ' ');
                return note;
            }
            case What::Group:
                switch (a.groups()[hover->n].kind) {
                    case Group::Pinned: return "What is on the Brush panel, and on the keys 1 to 9";
                    case Group::Recent: return "What you painted with last";
                    case Group::Set: return "Click to open, twice to rename, drag to move";
                }
                break;
            default: break;
        }
    }
    return searches ? finds : many(a.library.count(), "brush") + " in " + many(a.library.sets().size(), "set");
}

// What stands where there is no brush to show, in one line or two.
std::string instead_of_brushes(const App& a) {
    if (!a.browse.search.text.empty()) return "There is no brush called " + quoted(a.browse.search.text);
    switch (a.browse.group.kind) {
        case Group::Pinned: return "No brush is pinned.\nDrag one onto “Pinned” to have it on the Brush panel.";
        case Group::Recent: return "You have not painted with any brush yet.\nThose that you paint with show up here.";
        case Group::Set: break;
    }
    return "There is no brush in this set yet.\nDrag some onto its name, or make a new one.";
}

}  // namespace

double Stock::foot() const { return LISTS_Y + double(rows) * ENTRY_H; }
double Stock::h() const { return foot() + BUTTONS_H + HINTS_H; }

std::vector<Part> library_parts(const Stock& s) {
    constexpr Panel p = Panel::Library;
    std::vector<Part> out{{Spot::close(p), {s.w - TITLE_H, 0, TITLE_H, TITLE_H}}, {Spot::title(p), {0, 0, s.w, TITLE_H}}};
    auto add = [&](Act a, const Frame& at) { out.push_back({{What::Act, uint64_t(a)}, at}); };

    constexpr double top = TITLE_H + 8, high = 22;
    double x = s.w - SIDE;
    for (const auto& [act, wide] : {std::pair{Act::Import, 62.0}, std::pair{Act::NewSet, 66.0}, std::pair{Act::NewBrush, 78.0}}) {
        x -= wide;
        add(act, {x, top, wide, high});
        x -= 6;
    }
    const Frame search{SIDE, top, std::max(x - SIDE - 2, high), high};
    if (s.searches) add(Act::EndSearch, {search.x + search.w - high, top, high, high});
    out.push_back({{What::Search}, search});

    const double lists = s.foot() - LISTS_Y, wide = s.w - GROUPS_W;
    if (s.groups > s.groups_in_sight()) out.push_back({{What::GroupBar}, {GROUPS_W - 10, LISTS_Y, 10, lists}});
    if (s.brushes > s.in_sight()) out.push_back({{What::EntryBar}, {s.w - 10, LISTS_Y, 10, lists}});
    for (size_t i = 0; i < s.groups_in_sight(); i++)
        out.push_back({{What::Group, s.first_group + i}, {0, LISTS_Y + double(i) * GROUP_H, GROUPS_W, GROUP_H}});
    for (size_t i = 0; i < s.in_sight(); i++)
        out.push_back({{What::Entry, s.first + i}, {GROUPS_W, LISTS_Y + double(i) * ENTRY_H, wide, ENTRY_H}});

    const double below = s.foot() + (BUTTONS_H - ICON_W) / 2;
    for (size_t i = 0; i < SET_ACTS; i++) add(SET_BUTTONS[i], {6 + double(i) * ICON_STEP, below, ICON_W, ICON_W});
    for (size_t i = 0; i < BRUSH_ACTS; i++) add(BRUSH_BUTTONS[i], {GROUPS_W + 6 + double(i) * ICON_STEP, below, ICON_W, ICON_W});
    const double left = GROUPS_W + 6 + double(BRUSH_ACTS) * ICON_STEP + 10, room = s.w - SIDE - left;
    if (s.has_gone) add(Act::BringBack, {left, below + 2, std::max(room, 80.0), high});
    // Beside the hints it cuts them short, so it only goes there if there is no room above.
    const bool fits = !s.has_gone && room >= SHIPPED_W;
    const Frame shipped{s.w - SIDE - SHIPPED_W, fits ? below + 2 : s.foot() + BUTTONS_H + 1, SHIPPED_W, fits ? high : HINTS_H - 3};
    if (s.lacks_some) add(Act::BringShipped, shipped);
    return out;
}

LibraryFace LibraryFace::of(const App& a) {
    LibraryFace f{.scale = a.scale, .stock = a.stock(), .search = a.browse.search, .searching = a.browse.types == Browse::Types::Search};
    const Stock& s = f.stock;
    // Where something would go matters more than what the pointer is on.
    if (a.dragged().empty()) f.hover = on(a, Panel::Library);
    f.goal = a.goal();
    f.hint = hint_of(a);

    const std::vector<Group> groups = a.groups();
    for (size_t i = s.first_group; i < s.first_group + s.groups_in_sight(); i++) {
        const Group& g = groups[i];
        const paint::Set* const set = g.kind == Group::Set ? a.library.set(g.set) : nullptr;
        if (set && a.browse.types == Browse::Types::SetName && a.browse.named == g.set) f.named_group = i;
        f.groups.push_back({set ? set->name : g.kind == Group::Pinned ? "Pinned" : "Recent",
                            set ? set->brushes.size() : g.kind == Group::Pinned ? a.library.pins().size() : a.library.recent().size(),
                            !s.searches && g == a.browse.group});
    }
    const std::vector<std::string> all = a.shown_brushes();
    if (all.empty()) f.instead = instead_of_brushes(a);
    for (size_t i = s.first; i < s.first + s.in_sight(); i++) {
        const paint::Entry& e = *a.library.find(all[i]);
        const paint::Make& make = e.brush.make;
        const std::vector<std::string>& pins = a.library.pins();
        const size_t pin = size_t(std::find(pins.begin(), pins.end(), e.id) - pins.begin());
        if (a.browse.types == Browse::Types::BrushName && a.browse.named == e.id) f.named_brush = i;
        f.brushes.push_back({make->name, a.open_set() ? "" : a.library.set_of(e.id)->name, pin < pins.size() ? pin + 1 : 0, e.id == a.in_hand,
                             a.previews.find({make, s.w - GROUPS_W, SAMPLE_H, a.scale})});
    }
    if (f.named_group || f.named_brush) f.line = a.line;

    for (size_t i = 0; i < ACTS; i++) f.works[i] = a.can(Act(i));
    f.is_pinned = a.library.is_pinned(a.in_hand);
    f.gone = a.library.removed_last().value_or("");
    return f;
}

Board LibraryFace::draw(const Font& font) const {
    Board b = titled(stock.h(), scale, "Brush library", hover, font, stock.w);
    const double thin = 1 / scale, foot = stock.foot(), wide = stock.w - GROUPS_W - thin, lists = foot - LISTS_Y;
    auto is_on = [&](What what, size_t n) { return hover == Spot{what, n}; };

    for (size_t i = 0; i < groups.size(); i++) {
        const GroupRow& g = groups[i];
        const size_t n = stock.first_group + i;
        const double y = LISTS_Y + double(i) * GROUP_H;
        if (g.chosen) b.rect(thin, y, GROUPS_W - thin, GROUP_H, 0, {CHOSEN});
        else if (is_on(What::Group, n)) b.rect(thin, y, GROUPS_W - thin, GROUP_H, 0, {WHITE, 0.08});
        if (i > 0) b.rule(thin, y, GROUPS_W - thin, {n == FIXED_GROUPS ? EDGE : PANEL_LINE});
        if (named_group == n) {
            draw_line(b, line, {SIDE, y + 1.5, GROUPS_W - 2 * SIDE, 22}, font);
            continue;
        }
        const std::string count = std::to_string(g.count);
        const double end = GROUPS_W - 13 - font.width(count, 11.5);
        b.text(font, count, end, y + 17, 11.5, {g.chosen ? TEXT : SOFT, g.chosen ? 0.75 : 1});
        b.text(font, font.fit(g.name, 12.5, end - 14 - 8), 14, y + 17, 12.5, {TEXT});
    }

    for (size_t i = 0; i < brushes.size(); i++) {
        const BrushRow& r = brushes[i];
        const size_t n = stock.first + i;
        const double y = LISTS_Y + double(i) * ENTRY_H;
        if (r.marked) b.rect(GROUPS_W, y, wide, ENTRY_H, 0, {CHOSEN});
        else if (is_on(What::Entry, n)) b.rect(GROUPS_W, y, wide, ENTRY_H, 0, {WHITE, 0.08});
        if (i > 0) b.rule(GROUPS_W, y, wide, {PANEL_LINE});
        if (r.stroke) b.stamp(r.stroke->pixels, r.stroke->w, GROUPS_W, y + SAMPLE_Y);
        double end = stock.w - 14;
        if (r.pin != 0) {
            // The key that takes it.
            end -= 16;
            b.frame(end, y + 6, 16, 16, 3, 1, {TEXT, 0.5});
            b.text_mid(font, std::to_string(r.pin), end + 8, y + 18, 11, {TEXT, 0.85});
        }
        if (named_brush == n) {
            draw_line(b, line, {GROUPS_W + SIDE, y + 3, std::min(260.0, end - 8 - GROUPS_W - SIDE), 22}, font);
            continue;
        }
        const double left = GROUPS_W + 12, room = end - 8 - left;
        const std::string name = font.fit(r.name, 12.5, r.set.empty() ? room : room * 0.6);
        b.text(font, name, left, y + 18, 12.5, {TEXT});
        if (r.set.empty()) continue;
        const double after = font.width(name, 12.5) + 10;
        b.text(font, font.fit(r.set, 11.5, room - after), left + after, y + 18, 11.5, {r.marked ? TEXT : SOFT, r.marked ? 0.75 : 1});
    }
    if (brushes.empty()) {
        const size_t cut = instead.find('\n');
        const double mid = GROUPS_W + wide / 2, y = LISTS_Y + std::min(lists / 2, 100.0);
        const bool two = cut != std::string::npos;
        b.text_mid(font, font.fit(instead.substr(0, cut), 13, wide - 24), mid, y - (two ? 6 : 0), 13, {TEXT, 0.85});
        if (two) b.text_mid(font, font.fit(instead.substr(cut + 1), 12, wide - 24), mid, y + 14, 12, {SOFT});
    }

    // Which part of a list is in sight, if not all of it is.
    auto bar = [&](size_t all, size_t above, size_t seen, double right, What what) {
        if (seen >= all) return;
        const double part = lists / double(all);
        b.rect(right - 4, LISTS_Y + part * double(above), 3, std::max(part * double(seen), 8.0), 1.5, {WHITE, is_on(what, 0) ? 0.6 : 0.35});
    };
    bar(stock.groups, stock.first_group, stock.groups_in_sight(), GROUPS_W, What::GroupBar);
    bar(stock.brushes, stock.first, stock.in_sight(), stock.w - thin, What::EntryBar);
    if (goal && goal->kind == Goal::OnGroup)
        b.frame(thin, LISTS_Y + double(goal->n - stock.first_group) * GROUP_H, GROUPS_W - thin, GROUP_H, 2, 2 * scale, {MARK});
    else if (goal) {
        const bool left = goal->kind == Goal::BeforeGroup;
        const double rows = double(goal->n - (left ? stock.first_group : stock.first));
        b.rect(left ? thin : GROUPS_W, LISTS_Y + rows * (left ? GROUP_H : ENTRY_H) - 1, left ? GROUPS_W - thin : wide, 2, 0, {MARK});
    }

    b.rule(thin, LISTS_Y - thin, stock.w - 2 * thin, {EDGE});
    b.rule(thin, foot, stock.w - 2 * thin, {EDGE});
    b.rule(thin, foot + BUTTONS_H, stock.w - 2 * thin, {EDGE});
    b.rect(GROUPS_W - thin, LISTS_Y, thin, lists + BUTTONS_H, 0, {EDGE});

    double end = stock.w - SIDE;  // of the room for the hint
    for (const Part& p : library_parts(stock)) {
        const bool lit = hover == p.spot;
        if (p.spot == Spot{What::Act, uint64_t(Act::BringShipped)} && p.at.y > foot + BUTTONS_H) end = p.at.x - 10;
        if (p.spot.what == What::Search) {
            const double y = p.at.y + 4;
            constexpr double left = 20, right = 18;
            if (searching) draw_line(b, search, p.at, font, left, right);
            else {
                box(b, p.at, 2, {0x202020});
                b.frame(p.at.x, p.at.y, p.at.w, p.at.h, 2, 1, {WHITE, lit ? 0.4 : 0.15});
                const bool none = search.text.empty();
                const std::string text = font.fit(none ? "Search" : search.text, 12.5, p.at.w - 8 - left - right);
                b.text(font, text, p.at.x + 4 + left, p.at.y + 15.5, 12.5, {none ? SOFT : TEXT});
            }
            b.icon(icons::ZOOM, p.at.x + 5, y, 14, 2.4, {SOFT});
            // It is on the field, whose parts come after its own.
            const bool ends = hover == Spot{What::Act, uint64_t(Act::EndSearch)};
            if (stock.searches) b.icon(icons::CROSS, p.at.x + p.at.w - 18, y, 14, 2.4, {ends ? WHITE : SOFT});
            continue;
        }
        if (p.spot.what != What::Act) continue;
        const Act act = Act(p.spot.n);
        const bool can = works[p.spot.n];
        auto button = [&](const std::string& text) {
            draw_button(b, p.at, false, lit);
            draw_label(b, font, p.at, font.fit(text, 11.5, p.at.w - 10).c_str());
        };
        switch (act) {
            case Act::EndSearch: break;
            case Act::NewBrush: button("New brush"); break;
            case Act::NewSet: button("New set"); break;
            case Act::Import: button("Import"); break;
            case Act::BringBack: {
                const std::string all = "Bring back " + quoted(gone);
                button(font.width(all, 11.5) <= p.at.w - 10 ? all : "Bring back");
                break;
            }
            case Act::BringShipped: button("Bring back the app's brushes"); break;
            default:
                if (act == Act::Pin && can && is_pinned) box(b, p.at, 3, {CHOSEN});
                if (lit && can) box(b, p.at, 3, {WHITE, 0.12});
                b.icon(icon_of(act), p.at.x + 4, p.at.y + 4, 18, 1.8, {TEXT, can ? 1 : 0.35});
                break;
        }
    }
    b.text(font, font.fit(hint, 11.5, end - SIDE - 2), SIDE + 2, foot + BUTTONS_H + 16, 11.5, {SOFT});
    return b;
}

DraggedFace DraggedFace::of(const App& a) { return {a.scale, a.dragged()}; }

Board DraggedFace::draw(const Font& font) const {
    const std::string text = font.fit(name, 12.5, 200);
    const double w = font.width(text, 12.5) + 20, h = 24;
    Board b = body(w, h, ROUND, scale);
    b.rect(0, 0, w, h, ROUND, {CHOSEN});
    b.frame(0, 0, w, h, ROUND, 1, {EDGE});
    b.text(font, text, 10, 16.5, 12.5, {TEXT});
    return b;
}

}  // namespace app
