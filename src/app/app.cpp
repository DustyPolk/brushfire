#include "app/app.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "app/studio.hpp"
#include "paint/numbers.hpp"

namespace app {

using namespace paint;

namespace {

// How long a message stays, and how much longer for each of its bytes, so that a long one can be read as well.
constexpr uint64_t NOTE_NS = 2'000'000'000, LETTER_NS = 50'000'000;
constexpr uint64_t ROW_NS = 120'000'000;    // how long a row takes to go by while a layer is carried past the end
constexpr double STOP = 0.05;               // a canvas that is turned by hand stops this close to upright, in radians
constexpr double LEAST = 4;                 // units that the hand has to go for a part of the canvas

template <class T>
size_t index_of(const std::vector<T>& all, uint64_t id) {
    return size_t(std::find_if(all.begin(), all.end(), [&](const T& t) { return t.id == id; }) - all.begin());
}

// A brush of the library that is like this: the last one that was, if it still is, or else the first one. Empty if there is
// none.
template <class F>
std::string like(const Library& library, const std::string& last, F is_it) {
    if (const Entry* e = library.find(last); e && is_it(*e->brush.make)) return last;
    for (const Set& s : library.sets())
        for (const std::string& id : s.brushes)
            if (is_it(*library.find(id)->brush.make)) return id;
    return {};
}

}  // namespace

std::string last_part(const std::string& path) { return path.substr(path.rfind('/') + 1); }

App::App(double w_, double h_, double scale_) : w(w_ / scale_), h(h_ / scale_), scale(scale_), saved_(drawing.mark()) {
    place_of(Panel::Refs).open = place_of(Panel::Library).open = place_of(Panel::Report).open = false;
    browse.group.set = library.set_of(in_hand)->id;
    arrange();
}

App::App(App&&) = default;
App::~App() = default;

bool App::is_busy() const {
    if (studio) return studio->is_busy();
    return drawing.is_drawing() || rows_pass() != 0 || list_passes() != 0 || holds<Ruling>() || behind_;
}
bool App::is_holding() const { return studio ? studio->is_holding() : !std::holds_alternative<Nothing>(hold_); }
bool App::is_writing() const { return studio ? studio->typing.has_value() : naming || browse.types != Browse::Types::Nothing; }

// The view

void look_closer(Camera& camera, double factor, double x, double y) {
    const double now = camera.zoom;
    double next = now * factor;
    if ((now < 1 && next > 0.98) || (now > 1 && next < 1.02)) next = 1;
    camera.zoom_to(x, y, next);
}

void App::zoom_by(double factor, double x, double y) { look_closer(camera, factor, x, y); }

// Shows the canvas upright. If it is that already, makes it as big as life, and after that shows all of the drawing.
void App::zoom_home() {
    if (!camera.is_upright()) camera = upright();
    else if (camera.zoom != 1) camera.zoom_to(middle().x, middle().y, 1);
    else show_all();
}

// Turns the canvas around the middle of the window. It stops for a moment where its sides go up and across.
void App::turn_view(double turn) {
    constexpr double QUARTER = std::numbers::pi / 2;
    const double exact = std::round(turn / QUARTER) * QUARTER;
    camera.turn_to(middle().x, middle().y, std::abs(turn - exact) < STOP ? exact : turn);
}

Camera App::upright() const { return camera.upright(w * scale, h * scale); }

void App::show_all() {
    const auto all = drawing.all_bounds();
    camera = {};
    if (!all) return;
    // The toolbar is in front of the canvas.
    const double bar = BAR_H * scale;
    camera = Camera::fit_of(*all, w * scale, h * scale - bar);
    camera.pan(0, bar);
}

// The tools

void App::take(const std::string& id) {
    const Entry* e = library.find(id);
    if (!e) return;
    const Does does = e->brush.make->does;
    // Whoever takes an eraser wants to rub, whatever was drawn before. The last two take no brush, so whoever takes one
    // wants to paint.
    if (does == Does::Erase || draws == Draws::Fill || draws == Draws::Select) draw_as(Draws::Free);
    if (does == Does::Erase) eraser_ = id;
    else former_ = id;
    if (does == Does::Paint) painter_ = id;
    if (id != in_hand) borrowed.reset();
    in_hand = id;
}

Brush App::wielded() const {
    Brush b = brush();
    if (!borrowed || does_already(*borrowed)) return b;
    Recipe r = *b.make;
    r.does = *borrowed;
    b.make = std::make_shared<const Recipe>(std::move(r));
    return b;
}

void App::borrow(Does does) {
    const bool rubs = does == Does::Erase;
    if (does_already(does)) return say(quoted(brush().make->name) + (rubs ? " erases already" : " blends already"));
    borrowed = borrowed == does ? std::nullopt : std::optional(does);
    // Whoever does this wants to use the brush, which these draw modes would not.
    if (borrowed && (draws == Draws::Select || (draws == Draws::Fill && !rubs))) draw_as(Draws::Free);
}

// The brush that rubs out, for whoever turns the pen around or presses E: the last one there was in the hand, or any other
// of the library. Empty if there is none.
std::string App::rubber() const { return like(library, eraser_, [](const Recipe& r) { return r.does == Does::Erase; }); }

void App::toggle_eraser() {
    if (brush().make->does == Does::Erase) take(like(library, former_, [](const Recipe& r) { return r.does != Does::Erase; }));
    else if (const std::string id = rubber(); !id.empty()) take(id);
    else say("No brush in the library erases");
}

// Makes the brush wider by some steps, or thinner.
void App::grow(double steps) {
    Brush& b = sliders();
    const double now = double(b.size);
    double next = std::round(now * std::pow(1.15, steps));
    if (next == now) next += steps > 0 ? 1 : -1;
    b.size = std::clamp(float(next), b.make->least_size, b.make->most_size);
}

// Takes more of the shaking out of the lines by some steps, or less.
void App::steady(double steps) {
    float& smooth = sliders().smooth;
    smooth = whole_percent(double(smooth) + steps * 0.05);
}

// Makes the tip harder by some steps, or softer.
void App::harden(double steps) {
    if (!has_hardness(*wielded().make)) return say("The tip of " + quoted(brush().make->name) + " is a picture, which cannot be harder or softer");
    float& hard = sliders().hard;
    hard = whole_percent(double(hard) + steps * 0.05);
}

// Whoever chooses a color wants to paint with it, not to rub out or to blend.
void App::paint_with(look::Hsv c) {
    color = c;
    borrowed.reset();
    if (takes_color(*brush().make)) return;
    const std::string id = like(library, painter_, takes_color);
    if (!id.empty()) former_ = in_hand = id;
}

void App::choose(uint32_t rgb) { paint_with(look::Hsv::of(rgb, color)); }

// Puts a color that is painted with among the recent ones.
void App::remember(uint32_t rgb) {
    if (std::find(recent.begin(), recent.end(), rgb) != recent.end()) return;
    recent.insert(recent.begin(), rgb);
    if (recent.size() > RECENTS) recent.pop_back();
}

// Layers

// Paints on the layer whose row is pressed. Pressing it twice gives it another name.
void App::press_layer(uint64_t id, const Hand& hand) {
    const bool twice = last_row_ && last_row_->first == id && hand.at_ns < last_row_->second + TWICE_NS;
    drawing.choose(id);
    if (twice) {
        last_row_.reset();
        hold_ = Nothing{};
        naming = id;
        line = Line::of(drawing.layer().name);
    } else {
        last_row_ = {id, hand.at_ns};
        hold_ = Carrying{id, hand.y, false};
    }
}

void App::write(std::string_view text) {
    if (to_studio([&] { studio->write(text); }) || !is_writing()) return;
    typed().write(text);
    has_typed();
}

// Is done with a name or a search, and keeps it or not. A layer cannot be without a name.
void App::end_naming(bool keep) {
    end_typing(keep);
    const auto id = std::exchange(naming, std::nullopt);
    if (const std::string name = trimmed(line.text); id && keep && !name.empty()) drawing.rename_layer(*id, name);
}

// Puts the layer that the hand carries where the hand is.
void App::carry(uint64_t id) {
    const auto f = frame(Panel::Layers);
    if (!f || !pointer) return;
    const double row = (pointer->y / scale - f->y - LIST_HEAD) / ROW_H;
    const size_t down = first_row() + size_t(std::clamp(row, 0.0, double(row_count()) - 1));
    // Rows are counted from the top, and layers from the lowest one.
    drawing.move_layer(id, drawing.layers().size() - 1 - down);
    point();
}

// Which way the rows have to go because a layer is carried past the end of them. 0 if they can stay.
double App::rows_pass() const {
    const Carrying* c = std::get_if<Carrying>(&hold_);
    const auto f = frame(Panel::Layers);
    if (!c || !c->goes || !f || !pointer) return 0;
    const double y = pointer->y / scale - f->y - LIST_HEAD;
    if (y < 0 && first_row() > 0) return -1;
    return y > double(row_count()) * ROW_H && first_row() + row_count() < drawing.layers().size() ? 1 : 0;
}

// Moves the rows of the layers panel up by some rows, or down.
void App::scroll_by(double rows) {
    scroll_ = std::clamp(scroll_ + rows, 0.0, double(drawing.layers().size() - row_count()));
    if (const Carrying* c = std::get_if<Carrying>(&hold_); c && c->goes) carry(c->id);
    point();
}

// Gets the row of the layer that is painted on into sight.
void App::reveal() {
    const double row = double(drawing.layers().size() - 1 - drawing.at());
    scroll_ = std::clamp(double(first_row()), std::max(row - double(row_count()) + 1, 0.0), row);
}

void App::toggle_lock() {
    drawing.toggle_lock(drawing.layer().id);
    const Layer& l = drawing.layer();
    say(quoted(l.name) + (l.locked ? ": alpha lock is on. Paint only goes on what is there already." : ": alpha lock is off"));
}

// Clips the layer to the one below it, or no longer.
void App::toggle_clip() {
    const Layer& l = drawing.layer();
    const std::string name = quoted(l.name);
    if (drawing.at() == 0 && !l.clipped) return say(name + " is the lowest layer, so there is none that it could be clipped to");
    drawing.clip_layer(!l.clipped);
    say(l.clipped ? name + " is clipped. It only shows where there is paint on " + quoted(drawing.base_of(drawing.at()).name) + "." : name + " is no longer clipped");
}

void App::delete_layer(uint64_t id) {
    if (const size_t i = index_of(drawing.layers(), id); i < drawing.layers().size()) say("Deleted " + quoted(drawing.layers()[i].name) + ". Ctrl+Z brings it back.");
    drawing.delete_layer(id);
}

// Reference images

void App::place_reference(const std::string& name, uint32_t iw, uint32_t ih, std::vector<uint8_t> pixels, std::vector<uint8_t> raw) {
    const double vw = w * scale / camera.zoom, vh = std::max((h - BAR_H) * scale / camera.zoom, 64.0);
    const double wide = iw, high = ih, fit = std::min({1.0, vw * 0.65 / wide, vh * 0.65 / high});
    // However the canvas is turned, the image is upright on the screen.
    const Pose pose{place_at(w * scale / 2, (BAR_H + (h - BAR_H) / 2) * scale), std::max(wide * fit / 2, 4.0), std::max(high * fit / 2, 4.0), camera.lean()};
    selected_ref = drawing.add_reference(name, pose, iw, ih, std::move(pixels), std::move(raw));
    if (!refs_dismissed_) place_of(Panel::Refs).open = true;
    reveal_ref();
    point();
}

// Selects one so that its handles show, or no longer if it is that already.
void App::select_ref(uint64_t id) {
    drawing.settle();
    selected_ref = selected_ref == id ? std::nullopt : std::optional(id);
    point();
}

void App::delete_ref(uint64_t id) {
    if (const Reference* r = drawing.reference(id)) say("Deleted " + quoted(r->name) + ". Ctrl+Z brings it back.");
    drawing.delete_reference(id);
    if (selected_ref == id) selected_ref.reset();
    ref_scroll_ = std::min(ref_scroll_, double(drawing.references().size() - ref_row_count()));
    point();
}

void App::scroll_refs_by(double rows) {
    ref_scroll_ = std::clamp(ref_scroll_ + rows, 0.0, double(drawing.references().size() - ref_row_count()));
    point();
}

void App::reveal_ref() {
    if (!chosen_ref()) return;
    const double row = double(drawing.references().size() - 1 - index_of(drawing.references(), *selected_ref));
    ref_scroll_ = std::clamp(double(first_ref_row()), std::max(row - double(ref_row_count()) + 1, 0.0), row);
}

// The drawing

// A change was undone, or made again.
void App::has_turned() {
    // The hand must not go on with what was undone.
    const Pressing* p = std::get_if<Pressing>(&hold_);
    if (holds<Carrying, Shaping, Pulling, Posing>() || (p && (p->spot.what == What::Fade || p->spot.what == What::RefFade))) hold_ = Nothing{};
    if (!chosen_ref()) selected_ref.reset();
    reveal();
    reveal_ref();
    point();
    if (!drawing.shows(drawing.at())) say(quoted(drawing.layer().name) + " is hidden, so you may not see what changed");
}

std::string App::name() const { return path.empty() ? "Untitled" : last_part(path); }

void App::leave_for(Next next) {
    // First there is the brush in the studio, which may not be saved either.
    if (studio) {
        after_studio_ = next;
        studio->close();
        return heed_studio();
    }
    // A stroke that is being made is a part of the drawing, and so is a name.
    end_naming(true);
    drawing.settle();
    if (is_unsaved()) question = Question{false, next};
    else go(next);
    point();
}

void App::go(Next next) {
    switch (next) {
        case Next::New: show(Drawing(), {}, ""); break;
        case Next::Open: wish = Wish::Open; break;
        case Next::Quit: wish = Wish::Quit; break;
    }
}

void App::answer(uint64_t i) {
    if (!question) return;
    const Question asked = *question;
    question.reset();
    after_saving_.reset();
    point();
    if (!asked.fault.empty()) {
        if (i < 2) wish = i == 0 ? Wish::Quit : Wish::QuitAnyway;
    } else if (asked.exports) {
        part.reset();
        cutting = i == 1;
        if (i == 0) wish = Wish::Export;
        if (cutting) say("Drag a box around what should be in the picture. Esc stops.");
    } else if (i == 0) {
        after_saving_ = asked.next;
        wish = Wish::Save;
    } else if (i == 1) go(asked.next);
}

// Asks what a picture should show.
void App::ask_export() {
    end_naming(true);
    // Nothing that is still being changed should be in the way of choosing a part.
    drawing.settle();
    selected_ref.reset();
    if (holds<Cutting>()) hold_ = Nothing{};
    cutting = false;
    question = Question{true};
    point();
}

// The part of the canvas between where the hand began to choose one and where it is now, in whole places.
std::optional<Area> App::cut_area() const {
    const Cutting* c = std::get_if<Cutting>(&hold_);
    if (!c || !pointer) return {};
    const Point a = c->from, b = place_at(pointer->x, pointer->y);
    auto whole = [](double x) { return whole_number<int64_t>(std::round(x)); };
    return Area{whole(std::min(a.x, b.x)), whole(std::min(a.y, b.y)), whole(std::max(a.x, b.x)), whole(std::max(a.y, b.y))};
}

std::optional<std::array<Point, 4>> App::cut_box() const {
    const auto t = cut_area();
    if (!t) return {};
    const double x0 = double(t->x0), y0 = double(t->y0), x1 = double(t->x1), y1 = double(t->y1);
    return std::array{camera.to_window(x0, y0), camera.to_window(x1, y0), camera.to_window(x1, y1), camera.to_window(x0, y1)};
}

// The hand has chosen a part of the canvas, if it went far enough for that.
void App::end_cut() {
    const auto t = cut_area();
    if (!t) return;
    const double least = std::max(LEAST * scale / camera.zoom, 1.0);
    if (double(t->x1 - t->x0) < least || double(t->y1 - t->y0) < least) return;
    if (const auto all = drawing.bounds(); all && !t->meets(*all)) return say("Nothing is drawn there. Drag a box around something, or press Esc to stop.");
    cutting = false;
    part = t;
    wish = Wish::Export;
}

void App::has_saved(const std::string& to) {
    path = to;
    saved_ = drawing.mark();
    say("Saved " + name());
    if (const auto next = std::exchange(after_saving_, std::nullopt)) go(*next);
}

void App::has_not_saved_brushes(const std::string& fault) {
    question = Question{false, Next::Quit, fault};
    point();
}

// A file is being picked in another window, or not any more.
void App::go_away(bool is_away) {
    away = is_away;
    // Whatever was said until now is about something else.
    note.clear();
    point();
}

void App::show(Drawing d, Camera c, const std::string& from) {
    saved_ = d.mark();
    drawing = std::move(d);
    drawing_no++;
    camera = c;
    path = from;
    hold_ = Nothing{};
    left_off_.reset();
    lasso_.clear();
    naming.reset();
    selected_ref.reset();
    ref_scroll_ = 0;
    last_row_.reset();
    cutting = false;
    reveal();
    point();
}

void App::bring_back(Drawing d, Camera c, const std::string& from) {
    show(std::move(d), c, from);
    saved_.reset();
    say(from.empty() ? "Brought back the drawing you had not saved" : "Brought back what you had not saved of " + name());
}

void App::let_go() {
    // Nobody can be asked any more, so a changed brush becomes a new one, and the one from before stays as well.
    if (studio && studio->is_changed()) keep_brush(true);
    studio.reset();
    end_naming(true);
    drawing.settle();
    hold_ = Nothing{};
}

void App::say(std::string text) {
    note = std::move(text);
    note_until = 0;
}

void App::tell(Report r) {
    report = std::move(r);
    report_scroll_ = 0;
    place_of(Panel::Report).open = true;
    put_report();
    point();
}

void App::tick(uint64_t now_ns) {
    if (const Ruling* r = std::get_if<Ruling>(&hold_); r && now_ns >= r->until) rule();
    drawing.tick(now_ns);
    if (studio) studio->tick(now_ns);
    if (const double way = rows_pass(), lists = list_passes(); (way != 0 || lists != 0) && now_ns >= scrolled_ns_ + ROW_NS) {
        scrolled_ns_ = now_ns;
        if (way != 0) scroll_by(way);
        else scroll_library(over_groups(), lists);
    }
    make_room();
    if (!drawing.is_drawing()) behind_ = drawing.is_behind() || !previews.paint(strokes_in_sight());
    if (note_until == 0) note_until = now_ns + NOTE_NS + note.size() * LETTER_NS;
    if (now_ns >= note_until) note.clear();
}

// The studio

void App::change_brush(const std::string& id) {
    if (const Set* in = library.set_of(id)) open_studio(id, in->id);
}

void App::make_brush(const std::string& set) { open_studio("", set); }

void App::open_studio(const std::string& id, const std::string& set) {
    const Entry* const e = library.find(id);
    const Make make = e ? e->origin : std::make_shared<const Recipe>(new_brush());
    Studio::Subject subject{id, set, e ? e->brush : fresh(make), make, {}};
    for (const Set& s : library.sets())
        for (const std::string& other : s.brushes) subject.others.push_back(library.find(other)->brush.make);
    end_naming(true);
    lose_hand();
    space_ = false;
    borrowed.reset();
    studio = std::make_unique<Studio>(std::move(subject), colors(), w, h, scale);
    point();
}

bool App::studio_waits() const { return studio && (!away || studio->asks); }

// Does what the studio wants, and closes it once it is done.
void App::heed_studio() {
    switch (std::exchange(studio->wants, Studio::Wants::Nothing)) {
        case Studio::Wants::PictureFile: wish = Wish::OpenPicture; return point();
        case Studio::Wants::CanvasPicture: wish = Wish::CutPicture; return point();
        case Studio::Wants::Nothing:
            // Whoever does not want to lose the brush does not want to leave either.
            if (!studio->asks) after_studio_.reset();
            return point();
        case Studio::Wants::Keep: keep_brush(false); break;
        case Studio::Wants::Copy: keep_brush(true); break;
        case Studio::Wants::Close: break;
    }
    studio.reset();
    point();
    if (const auto next = std::exchange(after_studio_, std::nullopt)) leave_for(*next);
}

// Puts the brush of the studio into the library, or a new one like it. It comes out the way it was on the pad.
void App::keep_brush(bool as_new) {
    const Studio::Subject& from = studio->subject();
    Recipe r = studio->recipe();
    std::string id = from.id;
    // One that the library does not know is new, or somebody has removed it meanwhile.
    if (!library.find(from.id)) id = library.add(r, from.set, 0);
    else if (as_new) {
        id = library.copy(from.id);
        // The copy got a name that is still free, which is good unless the user has chosen one.
        if (r.name == library.find(from.id)->brush.make->name) r.name = library.find(id)->brush.make->name;
        Recipe was = *library.find(from.id)->brush.make;
        was.name = r.name;
        if (!(r == was)) r.note.clear();  // what it says is about the other one
        library.change(id, r);
        library.set_origin(id);
    } else if (studio->is_changed()) library.change(id, r);
    const Brush on_pad = studio->brush();
    Brush& b = *library.sliders(id);
    b.size = on_pad.size, b.opacity = on_pad.opacity, b.smooth = on_pad.smooth, b.hard = on_pad.hard, b.flow = on_pad.flow;
    // Another one may be in the hand by now, if a brush was imported meanwhile.
    take(id);
    if (id == from.id) return;
    say(quoted(r.name) + " is in the library now, and in your hand");
    show_brush(id);
}

// Keys

void App::key(uint32_t key, Mods mods, bool again) {
    hold_down(mods);
    if (question) {
        if (key == KEY_ENTER) answer(0);
        if (key == KEY_ESCAPE) answer(2);
        return;
    }
    // Only the desk knows what is in the clipboard. It writes that into the line, which may be one of the studio.
    if (is_writing() && !away && mods.ctrl && key == 'v') {
        wish = Wish::Paste;
        return;
    }
    if (to_studio([&] { studio->key(key, mods, again); })) return;
    if (away) {
        if (key == KEY_ESCAPE) wish = Wish::StopPicking;
        return;
    }
    if (is_writing()) {
        if (key == KEY_ENTER) take_found();
        if (key == KEY_ENTER || key == KEY_TAB || key == KEY_ESCAPE) end_naming(key != KEY_ESCAPE);
        else {
            typed().key(key, mods);
            has_typed();
        }
        return;
    }
    const Point m = middle();
    if (key == '=' || key == '+' || key == KEY_PAD_PLUS) return zoom_by(1.25, m.x, m.y);
    if (key == '-' || key == KEY_PAD_MINUS) return zoom_by(0.8, m.x, m.y);
    if (mods.ctrl) {
        if (key == 'z') mods.shift ? redo() : undo();
        else if (key == 'y') redo();
        else if (!again) command(key, mods);
        return;
    }
    switch (key) {
        // A key comes as what it writes without Shift, and on some keyboards that is the brace.
        case '[':
        case '{':
        case ']':
        case '}': {
            const int way = key == '[' || key == '{' ? -1 : 1;
            if (mods.alt) steady(way);
            else if (mods.shift) harden(way * 5);
            else grow(way);
            break;
        }
        // What the hand does must not jump to another place.
        case ',':
        case '.':
            if (!is_holding()) camera.turn_on(m.x, m.y, key == ',' ? -1 : 1);
            break;
        default:
            if (!again) letter(key);
            break;
    }
}

// Ctrl, Alt and Shift count for as long as they are held.
void App::hold_down(Mods mods) {
    const bool other = mods.shift != mods_.shift;
    mods_ = mods;
    // What the hand draws changes at once, and not only when the hand goes on.
    if (other) stretch();
}

void App::command(uint32_t key, Mods mods) {
    switch (key) {
        case 's': wish = mods.shift ? Wish::SaveAs : Wish::Save; break;
        case 'o': leave_for(Next::Open); break;
        case 'n': leave_for(Next::New); break;
        case 'q': leave_for(Next::Quit); break;
        case 'a': select_all(); break;
        case 'b': change_brush(in_hand); break;
        case 'd':
            if (!is_holding()) drawing.drop_area();
            break;
        case 'i': invert_area(); break;
        case 'e': ask_export(); break;
        case 'v': wish = mods.shift ? Wish::AddRef : Wish::Paste; break;
        case '0': camera.zoom_to(middle().x, middle().y, 1); break;
        default: break;
    }
}

void App::letter(uint32_t key) {
    switch (key) {
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
            if (key - '1' < library.pins().size()) take(library.pins()[key - '1']);
            break;
        case 'e':
            if (mods_.shift) borrow(Does::Erase);
            else toggle_eraser();
            break;
        case 'u': borrow(Does::Blend); break;
        case 'i': picking = !picking; break;
        case 'x': swap_colors(); break;
        case 's': perfect(); break;
        case 'n': toggle_draws(Draws::Line); break;
        case 'r': toggle_draws(Draws::Rectangle); break;
        case 'o': toggle_draws(Draws::Ellipse); break;
        case 't': toggle_draws(Draws::Triangle); break;
        case 'g': toggle_draws(Draws::Fill); break;
        case 'm':
            if (mods_.shift) next_outline();
            else toggle_draws(Draws::Select);
            break;
        case 'b': toggle(mods_.shift ? Panel::Library : Panel::Brushes); break;
        case 'c': toggle(Panel::Colors); break;
        case 'l': toggle(Panel::Layers); break;
        case 'v': toggle(Panel::Refs); break;
        case 'k': toggle_lock(), take_up(); break;
        case 'j': toggle_clip(), take_up(); break;
        case 'f':
        case KEY_HOME: show_all(); break;
        case 'h':
            if (!is_holding()) camera.flip(middle().x, middle().y);
            break;
        case KEY_SPACE: space_ = true; break;
        case KEY_F11: wish = Wish::FullScreen; break;
        case KEY_ENTER:
            selected_ref.reset();
            drawing.settle();
            break;
        case KEY_DELETE:
        case KEY_BACKSPACE:
            if (selected_ref) delete_ref(*selected_ref);
            else if (!is_holding()) delete_piece();
            break;
        case KEY_ESCAPE:
            if (cutting) {
                cutting = false;
                if (holds<Cutting>()) hold_ = Nothing{};
                say("");
                break;
            }
            if (holds<Moving>()) {
                hold_ = Nothing{};
                break;
            }
            if (frame(Panel::Report)) {
                toggle(Panel::Report);
                break;
            }
            // The library goes first if the pointer is on it, and last if there is something else to get rid of.
            if (frame(Panel::Library) && ((hover && hover->panel() == Panel::Library) || is_at_rest())) {
                close_library();
                break;
            }
            // First the dropper, the image that is selected and the handles go, then the area, and then the shapes. What was
            // taken up from the area goes along with it.
            if (!picking && !selected_ref) {
                if (drawing.area() && (draws == Draws::Select || !drawing.has_handles())) drawing.drop_area();
                else if (!drawing.has_handles()) draw_as(Draws::Free);
            }
            picking = false;
            selected_ref.reset();
            drawing.settle();
            break;
        case KEY_TAB: {
            // All away, or all back.
            const bool open = std::none_of(places_.begin(), places_.end(), [](const Place& p) { return p.open; });
            for (Place& p : places_) p.open = open;
            place_of(Panel::Refs).open = open && !drawing.references().empty() && !refs_dismissed_;
            place_of(Panel::Report).open = false;
            close_library();
            break;
        }
        default: break;
    }
}

void App::key_up(uint32_t key, Mods mods) {
    hold_down(mods);
    if (studio) studio->key_up(key);
    if (key == KEY_SPACE) space_ = false;
}

void App::lose_keys() {
    if (studio) studio->lose_keys();
    space_ = false;
    mods_ = {};
}

}  // namespace app
