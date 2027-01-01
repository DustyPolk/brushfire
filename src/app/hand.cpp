// What the hand does on the canvas, and what is shown of it.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "app/app.hpp"
#include "app/studio.hpp"
#include "paint/numbers.hpp"
#include "paint/pixels.hpp"
#include "paint/turns.hpp"

namespace app {

using namespace paint;

namespace {

constexpr double HANDY = 11;  // a handle can be taken hold of from this many units away
constexpr double LEAST = 4;   // units that the hand has to go before it draws a shape and not just clicks
constexpr uint64_t PRESS_NS = 60'000'000;  // a pen that presses no harder for so long has pressed as hard as it is about to
constexpr double SLIPS = 5;   // units that it may slip on a layer's row before the layer goes along
constexpr const char* BESIDE_AREA = "That is beside the selected area, so nothing is painted. Ctrl+D ends the selection.";

double far(Point a, Point b) { return length(minus(a, b)); }

}  // namespace

// The brush that the drawing gets from the hand. The other end of the pen always rubs out.
Brush App::held_brush() const {
    if (!turned_) return wielded();
    const Entry* e = library.find(rubber());
    return e ? e->brush : fresh(basic(Tool::Eraser));
}

// Whether the next press takes up a color. Alt has another meaning while areas are selected.
bool App::drops() const { return picking || (mods_.alt && (draws != Draws::Select || turned_)); }

// Whether the next press on the canvas is for something else than painting on it or pulling at what is there.
bool App::takes_aim() const { return space_ || drops() || cutting; }

// Shift adds to the area that is selected, and Alt takes away from it.
Joins App::joins_now() const { return mods_.alt ? Joins::Take : mods_.shift ? Joins::Add : joins; }

Touch App::touch(const Hand& hand) const {
    // With a brush of one pixel a mouse means the pixel it is on, not the corner of it, where four of them meet.
    const bool aims = !hand.pressure && held_brush().size <= 1;
    const Point p = aims ? place_at(std::floor(hand.x) + 0.5, std::floor(hand.y) + 0.5) : place_at(hand.x, hand.y);
    // The canvas may be turned, and it may be in a mirror.
    auto on_canvas = [&](double turns) {
        const Point way = heading(turns);
        return turns_of(minus(place_at(hand.x + way.x, hand.y + way.y), place_at(hand.x, hand.y)));
    };
    // A pen that is not twisted faces upward.
    return {p.x, p.y, hand.pressure, hand.tilt, hand.at_ns, float(on_canvas(double(hand.toward))), float(on_canvas(double(hand.twist) - 0.25) + 0.25)};
}

// Which way the hand is from the middle of the window.
double App::angle_of(const Hand& hand) const { return angle(minus({hand.x, hand.y}, middle())); }

// The colors to paint with. The first one is among the recent ones from now on.
Colors App::use_color() {
    if (takes_color(*held_brush().make)) remember(color.rgb());
    return colors();
}

// Takes up the color under the pointer, the way it looks on the white paper, with the reference images.
void App::take_color(const Hand& hand) {
    const Point p = place_at(hand.x, hand.y);
    choose(swapped(on_paper(drawing.seen_pixel(p.x, p.y))));
}

void App::press(Button button, const Hand& hand) {
    pointer = {hand.x, hand.y};
    if (to_studio([&] { studio->press(button, hand); })) return;
    turned_ = hand.eraser;
    tilt_ = hand.tilt;
    end_naming(true);
    point();
    if (is_holding()) return;  // one thing at a time
    holds_with_ = button;
    if (away && !question) return say("Choose a file in the other window, or press Esc to come back");
    if (hover) {
        if (button == Button::Left) press_on(*hover, hand);
        return;
    }
    if (button == Button::Middle || (space_ && button == Button::Left)) {
        if (mods_.shift) hold_ = Turning{camera.turn - angle_of(hand)};
        else hold_ = Panning{hand.x, hand.y};
        return;
    }
    if (button == Button::Right) return;
    const Point at = place_at(hand.x, hand.y);
    if (cutting) {
        hold_ = Cutting{at};
        return;
    }
    if (button == Button::Pick || drops()) {
        hold_ = Dropping{};
        return take_color(hand);
    }
    if (mods_.ctrl) {
        if (const auto id = drawing.reference_at(at)) {
            const Pose start = drawing.reference(*id)->pose;
            drawing.settle();
            selected_ref = id;
            hold_ = Posing{*id, {GripKind::Whole}, at, start};
            return reveal_ref();
        }
    }
    if (selected_ref) {
        if (const Reference* r = chosen_ref()) {
            auto held = grip();
            if (!held && r->shows() && r->pose.holds(at)) held = Grip{GripKind::Whole};
            if (held) {
                hold_ = Posing{r->id, *held, at, r->pose};
                return;
            }
        }
        selected_ref.reset();
    }
    if (const auto held = grip()) {
        hold_ = Pulling{*held, at};
        return;
    }
    // The other end of the pen is for rubbing, whatever is drawn.
    const Draws now = turned_ ? Draws::Free : draws;
    if (now == Draws::Select && joins_now() == Joins::New && drawing.holds(at, scale / camera.zoom)) {
        hold_ = Pulling{{GripKind::Whole}, at};
        return;
    }
    drawing.settle();
    if (now == Draws::Select) {
        lasso_ = {at};
        hold_ = Roping{at, outline, joins_now()};
        return;
    }
    if (!layer_takes_paint()) return;
    if (now == Draws::Fill) return fill_at(hand);
    if (now != Draws::Free) {
        hold_ = Shaping{at, hand.at_ns, false};
        return;
    }
    // With Shift a straight line leads here from where the last one ended.
    const std::optional<Point> from = mods_.shift ? left_off_ : std::nullopt;
    if (from && hand.pressure) hold_ = Ruling{*from, hand, hand.at_ns + PRESS_NS, *hand.pressure};
    else put_down(hand, from);
}

// Puts the brush on the canvas. With a place to come from it draws a straight line from there first, and goes on without
// smoothing, so that the line is at the hand at once.
void App::put_down(const Hand& hand, std::optional<Point> from) {
    hold_ = Stroking{};
    Brush b = held_brush();
    library.use(turned_ ? rubber() : in_hand);
    const Colors c = use_color();
    Touch t = touch(hand);
    if (from) {
        // Nothing is steadied, and no speed tells how hard a mouse presses.
        Recipe r = *b.make;
        r.stabilization = r.motion_filtering = r.pressure_smoothing = r.mouse_pressure = 0;
        b.make = std::make_shared<const Recipe>(std::move(r));
        b.smooth = 0;
        drawing.press(b, c, seen(), {from->x, from->y, t.pressure, t.tilt, t.at_ns, t.toward, t.twist});
        drawing.follow(t);
        drawing.tick(hand.at_ns + PRESS_NS);  // as if it rested, so that the line does not bend toward where the hand goes next
    } else drawing.press(b, c, seen(), t);
    left_off_ = place_at(hand.x, hand.y);
}

// Whether painting on the marked layer does anything. If not, it says why.
bool App::layer_takes_paint() {
    const Layer& l = drawing.layer();
    const std::string name = quoted(l.name);
    const bool empty = l.sheet.count() == 0;
    const Does does = held_brush().make->does;
    if (!l.shows()) {
        say(name + " is " + (l.shown ? "at 0% opacity. Turn it up" : "hidden. Show it") + " in the Layers panel to paint on it");
        return false;
    }
    const Layer& base = drawing.base_of(drawing.at());
    if (!base.shows()) {
        say(name + " is clipped to " + quoted(base.name) + ", which cannot be seen. Show that in the Layers panel to paint here");
        return false;
    }
    if (l.locked && (empty || does == Does::Erase)) {
        say(name + " has its alpha locked, so " + (empty ? "there is nothing on it to paint over" : "nothing on it can be erased") + ". K unlocks it.");
        return false;
    }
    const bool fills = draws == Draws::Fill && !turned_;
    if (does == Does::Blend && !fills && empty) {
        say("There is nothing on " + name + " to blend. The brush only mixes paint that is on one layer.");
        return false;
    }
    // It is painted all the same, and shows once there is something below.
    if (base.id != l.id && base.sheet.count() == 0) say("There is nothing on " + quoted(base.name) + " yet, so what you paint on " + name + " does not show. J unclips it.");
    return true;
}

// Fills the place under the hand, or clears it if that is what the eraser would do.
void App::fill_at(const Hand& hand) {
    const Point p = place_at(hand.x, hand.y);
    const uint32_t rgb = color.rgb();
    const bool clears = held_brush().make->does == Does::Erase;
    const std::string name = quoted(drawing.layer().name);
    const auto with = clears ? std::nullopt : std::optional(swapped(rgb));
    switch (drawing.fill(whole_number<int64_t>(std::floor(p.x)), whole_number<int64_t>(std::floor(p.y)), with, sight())) {
        case Filled::Done:
            if (!clears) remember(rgb);
            break;
        case Filled::Open: say("This place is not closed off. Close the line around it, and then fill it."); break;
        case Filled::Vast: say("This place is too big to fill at once"); break;
        case Filled::Beside: say(BESIDE_AREA); break;
        case Filled::Same:
            if (clears) say("There is nothing of " + name + " here to clear");
            else if (drawing.layer().locked) say(name + " has its alpha locked, and there is nothing on it here to paint over. K unlocks it.");
            break;
    }
}

// The part of the canvas that is in the window. If that is turned, it is a bit more.
Area App::sight() const {
    const double wide = w * scale, high = h * scale;
    Point low = place_at(0, 0), top = low;
    for (Point p : {place_at(wide, 0), place_at(0, high), place_at(wide, high)}) {
        low = {std::min(low.x, p.x), std::min(low.y, p.y)};
        top = {std::max(top.x, p.x), std::max(top.y, p.y)};
    }
    return {whole_number<int64_t>(std::floor(low.x)), whole_number<int64_t>(std::floor(low.y)), whole_number<int64_t>(std::ceil(top.x)),
            whole_number<int64_t>(std::ceil(top.y))};
}

// Draws the straight line that waits for the pen, unless that has not pressed at all yet.
void App::rule() {
    if (const Ruling* r = std::get_if<Ruling>(&hold_); r && r->to.pressure != 0.0f) put_down(Hand(r->to), Point(r->from));
}

void App::follow(const Hand& hand) {
    pointer = {hand.x, hand.y};
    if (to_studio([&] { studio->follow(hand); })) return;
    turned_ = hand.eraser;
    tilt_ = hand.tilt;
    point();
    if (Ruling* r = std::get_if<Ruling>(&hold_)) {
        const float press = hand.pressure.value_or(1);
        r->to.pressure = std::max(r->to.pressure.value_or(1), press);
        // No pen is held quite evenly.
        if (press > r->pressed + 0.01f) r->pressed = press, r->until = hand.at_ns + PRESS_NS;
        if (far({hand.x, hand.y}, {r->to.x, r->to.y}) >= LEAST * scale) rule();
    }
    if (holds<Stroking>()) {
        drawing.follow(touch(hand));
        if (drawing.tip()) left_off_ = place_at(hand.x, hand.y);
    } else if (Panning* last = std::get_if<Panning>(&hold_)) {
        camera.pan(hand.x - last->x, hand.y - last->y);
        *last = {hand.x, hand.y};
    } else if (const Turning* t = std::get_if<Turning>(&hold_)) turn_view(angle_of(hand) + t->behind);
    else if (const Pressing* p = std::get_if<Pressing>(&hold_)) {
        if (p->spot.slides()) slide(p->spot, hand);
    } else if (const Dragging* d = std::get_if<Dragging>(&hold_)) {
        place_of(d->panel) = kept_in(d->panel, {hand.x / scale - d->x, hand.y / scale - d->y, place_of(d->panel).open});
        if (d->panel == Panel::Library) browse.moved = true;
        else if (d->panel != Panel::Report) tidy_ = false;
    } else if (Carrying* c = std::get_if<Carrying>(&hold_)) {
        if (!c->goes && std::abs(hand.y - c->y) < SLIPS * scale) return;
        c->goes = true;
        last_row_.reset();
        carry(c->id);
    } else if (Moving* m = std::get_if<Moving>(&hold_)) {
        if (!m->goes && far({hand.x, hand.y}, {m->x, m->y}) < SLIPS * scale) return;
        m->goes = true;
        pressed_.reset();
    } else if (holds<Dropping>()) take_color(hand);
    else if (holds<Shaping, Pulling, Posing>()) stretch();
    else if (holds<Roping>()) throw_rope(hand);
}

void App::release(Button button, const Hand& hand) {
    if (to_studio([&] { pointer = {hand.x, hand.y}, studio->release(button, hand); })) return;
    // Another button has nothing to let go.
    if (button != holds_with_) return;
    follow(hand);
    rule();
    if (holds<Cutting>()) end_cut();
    if (holds<Roping>()) close_rope();
    const std::optional<Goal> to = goal();
    const Hold held = std::exchange(hold_, Nothing{});
    const uint64_t was = drawing.history().state();
    drawing.lift();
    if (std::holds_alternative<Stroking>(held) && drawing.area() && drawing.history().state() == was && left_off_ &&
        !drawing.area()->has(whole_number<int64_t>(std::floor(left_off_->x)), whole_number<int64_t>(std::floor(left_off_->y)))) say(BESIDE_AREA);
    if (std::holds_alternative<Dropping>(held)) picking = false;
    // The layer whose row was pressed is the marked one now.
    if (std::holds_alternative<Carrying>(held)) take_up();
    if (to) sort_in(std::get<Moving>(held), *to);
    // A button counts if it is let go where it was pressed.
    if (const Pressing* p = std::get_if<Pressing>(&held); p && hover == p->spot) click(p->spot);
}

void App::lose_hand() {
    if (studio) studio->lose_hand();
    hold_ = Nothing{};
    lasso_.clear();
    drawing.lift();
}

// Shapes

// Goes on with the shape or reference image that the hand draws or pulls, up to where the pointer is.
void App::stretch() {
    if (!pointer) return;
    const Point to = place_at(pointer->x, pointer->y);
    const bool alter = mods_.shift;
    if (const Posing* p = std::get_if<Posing>(&hold_)) return drawing.pose_reference(p->id, p->start.pulled(p->grip, p->from, to, alter, Sides::Stop));
    if (const Pulling* p = std::get_if<Pulling>(&hold_)) return drawing.pull(p->grip, p->from, to, alter);
    Shaping* s = std::get_if<Shaping>(&hold_);
    if (!s || (!s->begun && far(to, s->from) * camera.zoom < LEAST * scale)) return;
    // It is as wide and as high as it looks on the screen, however the canvas is turned.
    const double lean = camera.lean();
    const Point a = rotate(s->from, -lean), b = rotate(to, -lean);
    std::optional<Shape> shape;
    switch (draws) {
        case Draws::Line: shape = Shape::line(a, b, alter); break;
        case Draws::Rectangle: shape = Shape::formed(Form::Rectangle, a, b, alter); break;
        case Draws::Ellipse: shape = Shape::formed(Form::Ellipse, a, b, alter); break;
        case Draws::Triangle: shape = Shape::formed(Form::Triangle, a, b, alter); break;
        default: return;
    }
    if (s->begun) return drawing.reshape(shape->turned(lean));
    s->begun = true;
    library.use(in_hand);
    drawing.begin_shape(shape->turned(lean), wielded(), use_color(), seen(), s->at_ns);
}

// Makes the last line into the shape it was meant to be, or a shape into a more regular one. The hand need not let go
// first, and has nothing in it afterwards.
void App::perfect() {
    if (holds<Stroking, Ruling, Shaping, Pulling, Posing>()) hold_ = Nothing{};
    selected_ref.reset();
    if (!drawing.perfect()) say("Draw a line or a shape first. Then S makes it perfect.");
}

// Areas, and pieces of a layer

// Whether something of the layer can be taken up. If not, it says why.
bool App::can_select() {
    const Layer& l = drawing.layer();
    const std::string name = quoted(l.name);
    if (!drawing.shows(drawing.at())) say(name + " cannot be seen. Show it in the Layers panel to move something on it.");
    else if (l.locked) say(name + " has its alpha locked, so nothing on it can be moved. K unlocks it.");
    else if (l.sheet.count() == 0) say("There is nothing on " + name + " to select");
    else return true;
    return false;
}

// Takes up all that is on the layer.
void App::select_all() {
    if (is_holding()) return;
    selected_ref.reset();
    drawing.settle();
    if (!can_select()) return;
    drawing.drop_area();
    // The next press is to move it, and not to paint over it.
    draws = Draws::Select;
    if (drawing.take_up() == Picked::Vast) say("This is too big to move at once");
}

// The hand draws something else from now on. What was taken up is set down before that, or its handles would be in the way.
void App::draw_as(Draws d) {
    const Draws was = std::exchange(draws, d);
    if (was == d) return;
    if (was == Draws::Select) {
        drawing.settle();
        joins = Joins::New;
    }
    take_up();
}

// Takes up what the marked layer has in the area, so that it can be moved, if the hand is there for that. If there is
// nothing, the area is good for painting all the same.
void App::take_up() {
    // A button that is still pressed is in nobody's way.
    if (draws != Draws::Select || !drawing.area() || drawing.has_handles() || (is_holding() && !holds<Pressing>())) return;
    const Layer& l = drawing.layer();
    if (!drawing.shows(drawing.at()) || l.locked || l.sheet.count() == 0) return;
    if (drawing.take_up() == Picked::Vast) say("There is too much in there to move at once, but you can paint in there");
}

// The hand goes on with the line around something.
void App::throw_rope(const Hand& hand) {
    const Roping* const r = std::get_if<Roping>(&hold_);
    if (!r) return;
    const Point p = place_at(hand.x, hand.y);
    if (r->outline == Outline::Freehand) {
        if (lasso_.empty() || far(p, lasso_.back()) * camera.zoom >= 1.5) lasso_.push_back(p);
        return;
    }
    // Its sides go up and across on the screen, however the canvas is turned.
    const double lean = camera.lean();
    const Point a = rotate(r->from, -lean), b = rotate(p, -lean), mid = times(plus(a, b), 0.5), half = times(minus(b, a), 0.5);
    lasso_.clear();
    if (r->outline == Outline::Rectangle) lasso_ = {a, {b.x, a.y}, b, {a.x, b.y}};
    else {
        // So many corners that they are off from the round line by less than a tenth of a pixel.
        const int n = int(clamp(9 * std::sqrt(std::max(std::abs(half.x), std::abs(half.y))), 32.0, 1000.0));
        for (int i = 0; i < n; i++) {
            const Point on = rotate({1, 0}, i * 2 * std::numbers::pi / n);
            lasso_.push_back({mid.x + half.x * on.x, mid.y + half.y * on.y});
        }
    }
    for (Point& q : lasso_) q = rotate(q, lean);
}

// The line around something is closed. A mere click is none, and lets go of the area.
void App::close_rope() {
    const Roping r = std::get<Roping>(hold_);
    const std::vector<Point> places = std::exchange(lasso_, {});
    hold_ = Nothing{};
    if (std::none_of(places.begin(), places.end(), [&](Point p) { return far(p, places[0]) * camera.zoom >= LEAST * scale; })) {
        if (r.joins == Joins::New) drawing.drop_area();
        return;
    }
    if (r.joins == Joins::Take && !drawing.area()) return say("There is no selected area to take that away from");
    drawing.select(places, r.joins);
    if (!drawing.area()) return say(r.joins == Joins::New ? "There is no room inside of that line. Draw it around something." : "Nothing is left of the selected area");
    take_up();
    if (r.joins != Joins::New) return;
    say(drawing.has_handles() ? "Drag it to move it, or take a brush: paint only goes in there now. Ctrl+D ends that."
                              : "Paint only goes in there now, on every layer. Take a brush, or Ctrl+D to end it.");
}

void App::next_outline() {
    if (is_holding()) return;
    if (draws == Draws::Select) outline = Outline((int(outline) + 1) % 3);
    draw_as(Draws::Select);
}

// What was beside the area is in it now, and the other way round.
void App::invert_area() {
    if (is_holding()) return;
    if (!drawing.area()) return say("Select an area first: press M, and draw a line around it");
    drawing.invert_area();
    take_up();
}

// Deletes what was taken up, or what the layer has in the area while a brush is in the hand.
void App::delete_piece() {
    if (!drawing.has_handles()) {
        if (!drawing.area() || !can_select()) return;
        switch (drawing.take_up()) {
            case Picked::Done: break;
            case Picked::Nothing: return say("There is nothing of " + quoted(drawing.layer().name) + " in the selected area");
            case Picked::Vast: return say("There is too much in there to delete at once");
        }
    }
    drawing.delete_piece();
}

std::vector<Point> App::rope() const {
    std::vector<Point> out;
    for (Point p : lasso_) out.push_back(camera.to_window(p.x, p.y));
    return out;
}

// What to show of the pointer

std::vector<Handle> App::handles() const {
    // They would be in the way of a shape that is only just drawn.
    if (holds<Shaping>()) return {};
    const double unit = scale / camera.zoom;
    std::vector<Handle> out;
    if (drawing.has_handles()) out = drawing.grips(unit);
    else if (const Reference* r = chosen_ref(); r && r->shows()) out = r->pose.grips(unit);
    for (Handle& g : out) g.at = camera.to_window(g.at.x, g.at.y);
    return out;
}

std::optional<std::array<Point, 4>> App::handle_box() const {
    if (holds<Shaping>()) return {};
    auto box = drawing.frame(scale / camera.zoom);
    if (const Reference* r = chosen_ref(); !box && r && r->shows()) box = r->pose.corners();
    if (box)
        for (Point& p : *box) p = camera.to_window(p.x, p.y);
    return box;
}

std::optional<Grip> App::grip() const {
    if (const Pulling* p = std::get_if<Pulling>(&hold_)) return p->grip;
    if (const Posing* p = std::get_if<Posing>(&hold_)) return p->grip;
    if (!pointer || is_holding() || hover || takes_aim()) return {};
    std::optional<Grip> best;
    double least = HANDY * scale;
    for (const Handle& g : handles())
        if (const double off = far(g.at, *pointer); off <= least) best = g.grip, least = off;
    return best;
}

// Whether the pointer is over a reference image that a click would grab.
bool App::over_ref() const {
    if (!pointer || is_holding() || hover || takes_aim()) return false;
    const Point at = place_at(pointer->x, pointer->y);
    const Reference* r = chosen_ref();
    return (r && r->shows() && r->pose.holds(at)) || (mods_.ctrl && drawing.reference_at(at));
}

// Whether the hand would move the piece that is taken up.
bool App::over_piece() const {
    return pointer && draws == Draws::Select && joins_now() == Joins::New && !turned_ && !is_holding() && !hover && !takes_aim() &&
           drawing.holds(place_at(pointer->x, pointer->y), scale / camera.zoom);
}

Cursor App::cursor() const {
    if (studio && !is_waiting()) return studio->cursor();
    const Carrying* c = std::get_if<Carrying>(&hold_);
    const Moving* m = std::get_if<Moving>(&hold_);
    if (holds<Panning, Turning, Dragging, Posing>() || (c && c->goes) || (m && m->goes)) return Cursor::Move;
    if (holds<Pressing>() || hover) return Cursor::Arrow;
    return space_ || grip() || over_ref() || over_piece() ? Cursor::Move : Cursor::Cross;
}

std::optional<Ring> App::ring() const {
    const bool painting = holds<Stroking, Ruling>() || (!is_holding() && !hover);
    if (!pointer || !painting || takes_aim() || grip() || over_ref()) return {};
    // These take no brush.
    if ((draws == Draws::Fill || draws == Draws::Select) && !turned_ && !is_holding()) return {};
    const double r = double(reach(held_brush(), tilt_)) * camera.zoom;
    return r < 3 ? std::nullopt : std::optional(Ring{*pointer, r});
}

std::optional<App::Tether> App::tether() const {
    const auto tip = drawing.reached();
    if (!pointer || !tip) return {};
    const Point to = camera.to_window(tip->x, tip->y);
    const Brush b = held_brush();
    const double off = far(to, *pointer) - double(reach(b, tilt_)) * camera.zoom;
    if ((b.smooth <= 0 && b.make->stabilization <= 0 && b.make->motion_filtering <= 0) || off < 10) return {};
    return Tether{*pointer, to, float(std::clamp((off - 10) / 20, 0.0, 1.0))};
}

}  // namespace app
