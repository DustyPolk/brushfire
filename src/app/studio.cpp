#include "app/studio.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "app/values.hpp"
#include "paint/crew.hpp"
#include "paint/numbers.hpp"
#include "paint/sources.hpp"

namespace app {

using namespace paint;

namespace {

constexpr auto SLICE = std::chrono::milliseconds(8);  // of making pictures to choose from, for one picture of the window
constexpr size_t AT_ONCE = 4;                         // of those are shared out to the cores together
constexpr double EDGE = 16;         // units beside what stands in the middle
constexpr double SLIDER_H = 44, LINE_H = 34, HEADING_H = 30, PICTURE_H = 80, BUTTON_H = 26;
constexpr double GAP_W = 6;         // between things that belong together
constexpr double LETTER_W = 6;      // about as wide as a letter on a button is
constexpr double KNOT = 9;          // a knot can be taken hold of from this many units away
constexpr double NEAR = 14;         // and the line gets a new one from so many
constexpr double OUT = 24;          // a knot that is dragged so far beside the square is taken out
constexpr double SLIPS = 4;         // units that the pointer may go while it still counts as resting
constexpr size_t FEW = 6;           // choices that are all shown as buttons

// The sliders for smoothing, hardness and flow are settings in the studio. They begin the way the user left them.
Make as_held(const Brush& b) {
    const Recipe& is = *b.make;
    if (is.smooth == b.smooth && is.hard == b.hard && is.flow == b.flow) return b.make;
    Recipe r = is;
    r.smooth = b.smooth, r.hard = b.hard, r.flow = b.flow;
    return std::make_shared<const Recipe>(std::move(r));
}

// Whether paint of this color, 0xBBGGRR, could hardly be seen on white paper.
bool is_light(uint32_t c) { return double(c & 255) * 0.3 + double(c >> 8 & 255) * 0.59 + double(c >> 16 & 255) * 0.11 > 200; }

float whole_percent(double t) { return float(std::round(std::clamp(t, 0.0, 1.0) * 100)) / 100; }

const Recipe& plain() {
    static const Recipe r;
    return r;
}

std::span<const Source> sources(bool grain) { return grain ? grain_sources() : tip_sources(); }

// Changes a setting. The two ends of a slider cannot pass each other, so one takes the other along.
void put(Recipe& r, const Setting& s, float value) {
    s.set(r, value);
    if (r.least_size > r.most_size) r.least_size = r.most_size = s.get(r);
    if (r.least_opacity > r.most_opacity) r.least_opacity = r.most_opacity = s.get(r);
}

}  // namespace

float size_on(const Recipe& r, double t) {
    const double least = double(r.least_size), most = double(r.most_size);
    return float(std::clamp(std::round(least * std::pow(most / least, t)), least, most));
}

double place_on(const Recipe& r, float size) {
    const double least = double(r.least_size), most = double(r.most_size);
    if (most <= least) return 1;
    return std::log(std::clamp(double(size), least, most) / least) / std::log(most / least);
}

Studio::Studio(Subject subject, Colors colors, double w_, double h_, double scale_)
    : w(w_), h(h_), scale(scale_), dark(is_light(colors.first)), pad(colors, {subject.brush}, paper().w, paper().h), subject_(std::move(subject)),
      make_(as_held(subject_.brush)), first_(make_) {
    Brush b = subject_.brush;
    b.make = make_;
    use(std::move(b), 1);
    for (const Recipe* r : {make_.get(), make_->second.get()}) {
        if (r && r->tip) keep_found(r->tip, false);
        if (r && r->grain) keep_found(r->grain, true);
    }
}

// Where things are

Frame Studio::frame(Panel p) const {
    const double left = std::clamp(std::round(w * 0.16), 110.0, 150.0), wide = std::clamp(std::round(w * 0.38), 230.0, 340.0);
    const double words = std::round(std::min(wide < 300 ? 120.0 : 92.0, (h - BAR_H) * 0.4));
    switch (p) {
        case Panel::Question:
            if (!asks) return {};
            return {std::round((w - QUESTION_W) / 2), std::round((h - QUESTION_H) / 2), QUESTION_W, QUESTION_H};
        case Panel::Bar: return {0, 0, w, BAR_H};
        case Panel::Sections: return {0, BAR_H, left, h - BAR_H};
        case Panel::Settings: return {left, BAR_H, wide, h - BAR_H - words};
        case Panel::Words: return {left, h - words, wide, words};
        case Panel::Foot: break;
    }
    return {left + wide, h - BAR_H, std::max(w - left - wide, 1.0), BAR_H};
}

Frame Studio::paper() const {
    const Frame foot = frame(Panel::Foot);
    const double x = std::round(foot.x * scale), y = std::round(BAR_H * scale);
    return {x, y, std::max(std::round(w * scale) - x, 1.0), std::max(std::round(foot.y * scale) - y, 1.0)};
}

std::vector<Studio::Part> Studio::parts(Panel p) const {
    std::vector<Part> out;
    switch (p) {
        case Panel::Question:
            for (const app::Part& q : question_parts(false)) out.push_back({{What::Answer, size_t(q.spot.n)}, q.at});
            break;
        case Panel::Bar: {
            double x = 6;
            for (What what : {What::Undo, What::Redo, What::Reset}) out.push_back({{what}, {x, 0, 46, BAR_H}}), x += 46;
            const double left = x + 10;
            x = w - 10;
            auto button = [&](What what, double wide) { out.push_back({{what}, {x - wide, 9, wide, 30}}), x -= wide + 8; };
            button(What::Done, 72);
            button(What::Cancel, 72);
            // A new brush is a new one already.
            if (!is_new() && w > 520) button(What::Copy, 100);
            const double wide = std::min(x - 10 - left, 300.0);
            // In the middle of the window, unless something is there.
            if (wide >= 60) out.push_back({{What::Title}, {std::clamp(std::round((w - wide) / 2), left, x - 10 - wide), 10, wide, 28}});
            break;
        }
        case Panel::Sections: {
            const Frame at = frame(p);
            double y = 8;
            if (make_->second) {
                const double half = (at.w - 16) / 2;
                out.push_back({{What::Which, 0}, {8, y, half, BUTTON_H}});
                out.push_back({{What::Which, 1}, {8 + half, y, half, BUTTON_H}});
                y += BUTTON_H + 10;
            }
            const double high = std::clamp((at.h - y) / SECTIONS, 16.0, 32.0);
            for (size_t i = 0; i < size_t(SECTIONS); i++) out.push_back({{What::Section, i}, {0, y, at.w, high}}), y += high;
            break;
        }
        case Panel::Settings: return setting_parts();
        case Panel::Words: break;
        case Panel::Foot: {
            constexpr What BUTTONS[] = {What::Clear, What::Examples, What::Paper};
            const double wide = frame(p).w, button = 50;
            // What there is no room for is left out, the last things first.
            const double slider = std::clamp((wide - 3 * button - 16) / 3, 74.0, 120.0);
            double x = 8;
            for (What what : {What::Size, What::Opacity, What::Pressure})
                if (x + slider <= wide) out.push_back({{what}, {x, 0, slider, BAR_H}}), x += slider;
            const int buttons = std::min(int((wide - 6 - x) / button), 3);
            x = wide - 6 - buttons * button;
            for (int i = 0; i < buttons; i++) out.push_back({{BUTTONS[i]}, {x, 0, button, BAR_H}}), x += button;
            break;
        }
    }
    return out;
}

// What stands in the middle, from the top down. What is smaller comes before the row that it is on.
struct Studio::Rows {
    double wide;
    double y = 8;  // where the next one begins
    std::vector<Part> out = {};

    double inside() const { return wide - 2 * EDGE; }

    void row(Spot spot, double high) {
        out.push_back({spot, {0, y, wide, high}});
        y += high;
    }

    // Cells that fill the width, some in a row.
    void cells(size_t many, size_t across, double high, auto spot) {
        const double cell = (inside() - GAP_W * double(across - 1)) / double(across);
        for (size_t i = 0; i < many; i++)
            out.push_back({spot(i), {EDGE + double(i % across) * (cell + GAP_W), y + double(i / across) * (high + GAP_W), cell, high}});
        y += double((many + across - 1) / across) * (high + GAP_W);
    }
};

std::vector<Studio::Part> Studio::setting_parts() const {
    Rows rows{frame(Panel::Settings).w};
    if (section == Section::Shape || section == Section::Grain) add_picture(rows);
    if (section == Section::Pen) add_pressure(rows);
    if (section == Section::Second) add_second(rows);
    std::string_view group;
    for (size_t i = 0; i < settings().size(); i++) {
        const Setting& s = settings()[i];
        if (s.section != section || (second && !counts_in_second(s))) continue;
        if (group != s.group) {
            group = s.group;
            // Above the first one there is nothing to be apart from.
            rows.row({What::Heading, i}, rows.out.empty() ? HEADING_H - 8 : HEADING_H + 4);
        }
        add_setting(rows, i);
    }
    return std::move(rows.out);
}

// The tip or the grain, and below it what there is to choose from.
void Studio::add_picture(Rows& rows) const {
    const bool grain = wants_grain();
    const Spot block{What::Picture, size_t(grain)};
    rows.row(block, PICTURE_H);
    if (open != block) return;
    rows.cells(2, 2, BUTTON_H, [](size_t i) { return Spot{i == 0 ? What::FromFile : What::FromCanvas}; });
    const size_t own = sources(grain).size() + 1, across = size_t(std::max(std::floor((rows.inside() + GAP_W) / (46 + GAP_W)), 1.0));
    const double side = (rows.inside() - GAP_W * double(across - 1)) / double(across);
    rows.cells(own + found_[grain].size(), across, side, [&](size_t i) { return i < own ? Spot{What::Source, i} : Spot{What::Found, i - own}; });
    rows.y += 6;
}

// The line for the pressure.
void Studio::add_pressure(Rows& rows) const {
    const double inside = rows.inside(), side = std::min(inside, 200.0);
    const Frame square{EDGE, rows.y + 24, side, side};
    const std::vector<Bend::Knot>& knots = shown().pressure.knots();
    for (size_t i = 0; i < knots.size(); i++) {
        const double x = square.x + double(knots[i].x) * side, y = square.y + double(1 - knots[i].y) * side;
        rows.out.push_back({{What::Knot, i}, {x - KNOT, y - KNOT, 2 * KNOT, 2 * KNOT}});
    }
    if (inside - side >= 90) rows.out.push_back({{What::Straight}, {EDGE + side + 14, square.y + side - BUTTON_H, inside - side - 14, BUTTON_H}});
    rows.out.push_back({{What::Square}, square});
    rows.y += side + 46;
}

void Studio::add_second(Rows& rows) const {
    if (make_->second) {
        // The button is beside the name, if there is room for both.
        const bool beside = rows.wide >= 300;
        const double y = rows.y + (beside ? (PICTURE_H - BUTTON_H) / 2 : PICTURE_H);
        rows.out.push_back({{What::DropSecond}, {rows.wide - EDGE - 84, y, 84, BUTTON_H}});
        rows.row({What::ToSecond}, PICTURE_H);
        if (!beside) rows.y += BUTTON_H;
    } else {
        rows.cells(1, 1, BUTTON_H, [](size_t) { return Spot{What::AddSecond}; });
        if (open == Spot{What::AddSecond}) rows.cells(subject_.others.size() + 1, 2, BUTTON_H - 2, [](size_t i) { return Spot{What::Other, i}; });
    }
    rows.y += 6;
}

void Studio::add_setting(Rows& rows, size_t i) const {
    const Unit unit = settings()[i].unit;
    if (unit == Unit::Switch) return rows.row({What::Switch, i}, LINE_H);
    const double top = rows.y;
    if (unit == Unit::Choice) add_choices(rows, i);
    else {
        rows.out.push_back({{What::Number, i}, {rows.wide - EDGE - 62, top + 3, 66, 20}});
        rows.out.push_back({{What::Slider, i}, {EDGE - SLIDER_PAD, top + 23, rows.inside() + 2 * SLIDER_PAD, 20}});
        rows.y += SLIDER_H;
    }
    rows.out.push_back({{What::Name, i}, {0, top, rows.wide, rows.y - top}});
}

// Many choices are in a list that opens. A few are buttons beside the name, or below it if they are too wide for that.
void Studio::add_choices(Rows& rows, size_t i) const {
    const auto& choices = settings()[i].choices;
    const size_t many = choices.size();
    size_t letters = 0;
    for (const char* c : choices) letters = std::max(letters, std::string_view(c).size());
    const double cell = double(letters) * LETTER_W + 14, half = std::round(rows.inside() * 0.58), left = rows.wide - EDGE - half;
    auto choice = [&](size_t k) { return Spot{What::Choice, i, k}; };
    if (many > FEW) {
        rows.out.push_back({{What::List, i}, {left, rows.y + 4, half, BUTTON_H}});
        rows.y += LINE_H;
        if (open == Spot{What::List, i}) rows.cells(many, 3, BUTTON_H - 2, choice);
    } else if (double(many) * (cell + 2) <= half + 2) {
        const double each = (half + 2) / double(many);
        for (size_t k = 0; k < many; k++) rows.out.push_back({choice(k), {left + double(k) * each, rows.y + 4, each - 2, BUTTON_H}});
        rows.y += LINE_H;
    } else {
        rows.y += 30;
        rows.cells(many, size_t(std::clamp(std::floor((rows.inside() + GAP_W) / (cell + GAP_W)), 1.0, double(many))), BUTTON_H, choice);
    }
    rows.y += 2;
}

double Studio::settings_h() const {
    double end = 0;
    for (const Part& p : setting_parts()) end = std::max(end, p.at.y + p.at.h);
    return end + 10;
}

std::optional<Frame> Studio::where(Spot s) const {
    for (Panel p : {Panel::Question, Panel::Bar, Panel::Sections, Panel::Settings, Panel::Foot}) {
        const Frame f = frame(p);
        if (f.w == 0) continue;
        for (const Part& part : parts(p))
            if (part.spot == s) return Frame{f.x + part.at.x, f.y + part.at.y - (p == Panel::Settings ? scroll_ : 0), part.at.w, part.at.h};
    }
    return {};
}

std::optional<Studio::Spot> Studio::spot_at(double x, double y) const {
    for (Panel p : {Panel::Question, Panel::Bar, Panel::Sections, Panel::Settings, Panel::Words, Panel::Foot}) {
        if (asks && p != Panel::Question) return Spot{What::Blank};
        const Frame f = frame(p);
        if (!f.has(x, y)) continue;
        for (const Part& part : parts(p))
            if (part.at.has(x - f.x, y - f.y + (p == Panel::Settings ? scroll_ : 0))) return part.spot;
        return Spot{What::Blank};
    }
    return {};
}

void Studio::point(const Hand& hand) {
    pointer_ = {hand.x, hand.y};
    tilt_ = hand.tilt;
    pen_ = hand.pressure.has_value();
    if (wheeling_ && length(minus(*pointer_, wheeling_->from)) > SLIPS * scale) wheeling_.reset();
    point();
}

void Studio::point() { hover = pointer_ ? spot_at(pointer_->x / scale, pointer_->y / scale) : std::nullopt; }

void Studio::scroll_to(double y) {
    scroll_ = std::clamp(y, 0.0, std::max(settings_h() - frame(Panel::Settings).h, 0.0));
    point();
}

// Opens a list below what is pressed, or closes it again. All of it should be in sight, if there is room for that.
void Studio::unfold(Spot spot) {
    open = open == spot ? std::nullopt : std::optional(spot);
    double top = 0, end = 0;
    for (const Part& p : setting_parts()) {
        const What what = p.spot.what;
        if (p.spot == spot) top = p.at.y;
        const bool inside = spot.what == What::List ? what == What::Choice && p.spot.n == spot.n
                            : spot.what == What::Picture ? what == What::Source || what == What::Found : what == What::Other;
        if (inside) end = p.at.y + p.at.h;
    }
    scroll_to(end > 0 ? std::clamp(scroll_, std::min(end + 10 - frame(Panel::Settings).h, top - 4), top - 4) : scroll_);
}

void Studio::show(Section s, bool of_second) {
    second = of_second && make_->second;
    section = counts(s) ? s : Section::Shape;
    open.reset();
    scroll_to(0);
}

void Studio::resize(double w_, double h_, double scale_) {
    w = w_, h = h_, scale = scale_;
    const Frame p = paper();
    pad.resize(p.w, p.h);
    scroll_to(scroll_);
}

// The hand

void Studio::press(Button button, const Hand& hand) {
    point(hand);
    if (is_holding()) return;  // one thing at a time
    holds_with_ = button;
    // What was typed counts once the hand goes elsewhere.
    if (typing && hover != typing->spot) end_typing(true);
    if (hover) {
        if (button != Button::Left) return;
        const bool twice = last_press_ && last_press_->spot == *hover && hand.at_ns < last_press_->at_ns + TWICE_NS &&
                           length(minus(last_press_->at, *pointer_)) <= SLIPS * scale;
        last_press_ = twice ? std::nullopt : std::optional(Press{*hover, *pointer_, hand.at_ns});
        return press_on(Spot(*hover), hand, twice);
    }
    if (button == Button::Middle || (space_ && button == Button::Left)) hold_ = Panning{hand.x, hand.y};
    else if (button == Button::Left) {
        hold_ = Painting{};
        pad.press(touch(hand));
    }
}

void Studio::press_on(Spot spot, const Hand& hand, bool twice) {
    hold_ = Pressing{spot};
    switch (spot.what) {
        // These answer at once, the rest when they are let go.
        case What::Slider:
        case What::Name:
            // The first of the two presses has moved a slider, so both together are one change.
            if (twice) set(spot.n, settings()[spot.n].get(plain()), runs_);
            else if (++runs_; spot.what == What::Slider) hold_ = Sliding{spot, runs_, make_};
            break;
        case What::Size:
        case What::Opacity:
        case What::Pressure:
            if (!twice) hold_ = Sliding{spot, 0, make_};
            else if (spot.what == What::Pressure) use(brush(), 1);
            else {
                Brush b = brush();
                if (spot.what == What::Size) b.size = make_->size;
                else b.opacity = make_->opacity;
                use(std::move(b), pad.look().pressure);
            }
            break;
        case What::Number:
            if (!typing) type(spot, bare(settings()[spot.n], settings()[spot.n].get(shown())));
            break;
        case What::Which: show(section, spot.n == 1); break;
        case What::Section:
            if (counts(Section(spot.n))) show(Section(spot.n), second);
            break;
        case What::Choice: set(spot.n, float(spot.choice)); break;
        case What::Source:
        case What::Found: {
            const bool grain = wants_grain();
            const Picture p = spot.what == What::Found ? found_[grain][spot.n] : spot.n > 0 ? source_of(sources(grain)[spot.n - 1].key) : nullptr;
            change([&](Recipe& r) { (grain ? r.grain : r.tip) = p; });
            break;
        }
        case What::Knot:
        case What::Square: grab_knot(spot, hand, twice); break;
        default: break;
    }
    if (const Sliding* s = std::get_if<Sliding>(&hold_)) slide(Sliding(*s), hand);
}

void Studio::click(Spot spot) {
    switch (spot.what) {
        case What::Undo: turn_back(done_, undone_); break;
        case What::Redo: turn_back(undone_, done_); break;
        case What::Reset: adopt(reset()); break;
        case What::Title:
            if (!typing) type(spot, make_->name);
            break;
        case What::Copy: wants = Wants::Copy; break;
        case What::Cancel: close(); break;
        case What::Done: wants = Wants::Keep; break;
        case What::Switch: set(spot.n, settings()[spot.n].get(shown()) == 0); break;
        case What::List:
        case What::Picture:
        case What::AddSecond: unfold(spot); break;
        case What::FromFile: wants = Wants::PictureFile; break;
        case What::FromCanvas: wants = Wants::CanvasPicture; break;
        case What::Straight: change([](Recipe& r) { r.pressure = Bend(); }); break;
        case What::Other: {
            Recipe other = spot.n == 0 ? plain() : *subject_.others[spot.n - 1];
            other.second = nullptr;
            other.does = Does::Paint;  // only how much it covers counts, so it cannot erase or blend
            if (other.tip) keep_found(other.tip, false);
            if (other.grain) keep_found(other.grain, true);
            open.reset();
            change([&](Recipe& r) { r.second = std::make_shared<const Recipe>(std::move(other)); });
            break;
        }
        case What::ToSecond: show(Section::Shape, true); break;
        case What::DropSecond: change([](Recipe& r) { r.second = nullptr; }); break;
        case What::Clear: pad.clear(); break;
        case What::Examples: pad.show_examples(); break;
        case What::Paper: dark = !dark; break;
        case What::Answer: answer(spot.n); break;
        default: break;
    }
    point();
}

void Studio::follow(const Hand& hand) {
    point(hand);
    if (std::holds_alternative<Painting>(hold_)) pad.follow(touch(hand));
    else if (Panning* last = std::get_if<Panning>(&hold_)) {
        pad.camera.pan(hand.x - last->x, hand.y - last->y);
        *last = {hand.x, hand.y};
    } else if (const Sliding* s = std::get_if<Sliding>(&hold_)) slide(Sliding(*s), hand);
    else if (const Bending* b = std::get_if<Bending>(&hold_)) bend(Bending(*b), hand);
}

void Studio::release(Button button, const Hand& hand) {
    if (button != holds_with_) return;
    follow(hand);
    const Hold held = std::exchange(hold_, Nothing{});
    if (std::holds_alternative<Painting>(held)) pad.lift();
    // A button counts if it is let go where it was pressed.
    if (const Pressing* p = std::get_if<Pressing>(&held); p && hover == p->spot) click(p->spot);
}

void Studio::lose_hand() {
    if (std::holds_alternative<Painting>(hold_)) pad.lift();
    hold_ = Nothing{};
}

void Studio::leave_window() {
    pointer_.reset();
    point();
}

// Moves what is held on a slider to where the hand is.
void Studio::slide(const Sliding& held, const Hand& hand) {
    const auto at = where(held.spot);
    if (!at) return;
    const double t = std::clamp((hand.x / scale - at->x - SLIDER_PAD) / (at->w - 2 * SLIDER_PAD), 0.0, 1.0);
    Brush b = brush();
    switch (held.spot.what) {
        case What::Size: b.size = size_on(*make_, t); break;
        case What::Opacity: b.opacity = std::max(whole_percent(lerp(double(make_->least_opacity), double(make_->most_opacity), t)), 0.01f); break;
        case What::Pressure: return use(std::move(b), whole_percent(t));
        default: {
            const Setting& s = settings()[held.spot.n];
            return adopt(changed(held.from, [&](Recipe& r) { put(r, s, snapped(s, double(value_at(s, t)))); }), held.run);
        }
    }
    use(std::move(b), pad.look().pressure);
}

// The line for the pressure

Bend::Knot Studio::knot_at(const Hand& hand) const {
    const Frame at = *where({What::Square});
    return {float((hand.x / scale - at.x) / at.w), float(1 - (hand.y / scale - at.y) / at.h)};
}

// Takes hold of a knot, or of a new one if the line is pressed where it has none.
void Studio::grab_knot(Spot spot, const Hand& hand, bool twice) {
    const Bend& line = shown().pressure;
    std::vector<Bend::Knot> knots = line.knots();
    size_t i = spot.n;
    if (spot.what == What::Square) {
        const Bend::Knot at = knot_at(hand);
        const double side = where(spot)->w;
        double off = side;
        for (int k = 0; k <= 100; k++) off = std::min(off, std::hypot(double(at.x) - k / 100.0, double(at.y - line.at(float(k) / 100))) * side);
        if (off > NEAR || knots.size() >= Bend::MOST) return;
        i = size_t(std::find_if(knots.begin(), knots.end(), [&](const Bend::Knot& k) { return k.x > at.x; }) - knots.begin());
        knots.insert(knots.begin() + long(i), at);
    } else if (twice) {
        knots.erase(knots.begin() + long(i));
        if (knots.size() >= 2) change([&](Recipe& r) { r.pressure = Bend(knots); });
        return;
    }
    const float least = i > 0 ? knots[i - 1].x + 0.01f : 0, most = i + 1 < knots.size() ? knots[i + 1].x - 0.01f : 1;
    if (least > most) return;
    knots.erase(knots.begin() + long(i));
    const Bending held{std::move(knots), least, most, ++runs_};
    hold_ = held;
    if (spot.what == What::Square) bend(held, hand);
}

// The knot goes with the hand. Far beside the square it is gone, but the hand can still bring it back.
void Studio::bend(const Bending& held, const Hand& hand) {
    const Bend::Knot at = knot_at(hand);
    const double off = double(std::max({-at.x, at.x - 1, -at.y, at.y - 1})) * where({What::Square})->w;
    std::vector<Bend::Knot> knots = held.others;
    if (off < OUT || knots.size() < 2) knots.push_back({std::clamp(at.x, held.least, held.most), std::clamp(at.y, 0.0f, 1.0f)});
    change([&](Recipe& r) { r.pressure = Bend(std::move(knots)); }, held.run);
}

// The wheel

void Studio::wheel(double dx, double dy, const Hand& hand) {
    point(hand);
    if (asks || is_holding()) return;
    end_typing(true);
    if (!hover) {
        if (dx != 0) pad.camera.pan(-dx * 60 * scale, 0);
        if (dy != 0) zoom_by(std::pow(1.2, dy), hand);
        return;
    }
    if (dy == 0) return;
    if (!wheeling_) {
        const What what = hover->what;
        const bool slides = what == What::Slider || what == What::Number || what == What::Size || what == What::Opacity || what == What::Pressure;
        wheeling_ = Wheeling{slides ? hover : std::nullopt, {hand.x, hand.y}, 0, ++runs_};
    }
    if (!wheeling_->slider) {
        const double x = hand.x / scale, y = hand.y / scale;
        if (frame(Panel::Settings).has(x, y) || frame(Panel::Words).has(x, y)) scroll_to(scroll_ - dy * 48);
        return;
    }
    // A wheel without notches tells parts of a step.
    wheeling_->rest += dy;
    const int steps = int(wheeling_->rest);
    wheeling_->rest -= steps;
    const Spot spot = *wheeling_->slider;
    Brush b = brush();
    switch (spot.what) {
        case What::Size: return size_by(steps);
        case What::Opacity:
            b.opacity = std::clamp(whole_percent(double(b.opacity) + steps * 0.05), make_->least_opacity, make_->most_opacity);
            return use(std::move(b), pad.look().pressure);
        case What::Pressure: return use(std::move(b), whole_percent(double(pad.look().pressure) + steps * 0.05));
        default: {
            const Setting& s = settings()[spot.n];
            set(spot.n, moved(s, s.get(shown()), steps), wheeling_->run);
        }
    }
}

void Studio::zoom_by(double factor, const Hand& hand) {
    const Frame p = paper();
    look_closer(pad.camera, factor, hand.x - p.x, hand.y - p.y);
}

Touch Studio::touch(const Hand& hand) const {
    const Frame p = paper();
    const Point at = pad.camera.to_canvas(hand.x - p.x, hand.y - p.y);
    return {.x = at.x, .y = at.y, .pressure = hand.pressure, .tilt = hand.tilt, .at_ns = hand.at_ns, .toward = hand.toward, .twist = hand.twist};
}

// Keys

void Studio::key(uint32_t key, Mods mods, bool again) {
    if (asks) {
        if (key == KEY_ENTER) answer(0);
        if (key == KEY_ESCAPE) answer(2);
        return;
    }
    if (typing) {
        const bool is_command = mods.ctrl && key < KEY_NAMELESS && key != 'a';
        if (key == KEY_ENTER || key == KEY_TAB || key == KEY_ESCAPE || is_command) end_typing(key != KEY_ESCAPE);
        else typing->line.key(key, mods);
        if (!is_command) return;
    }
    const Frame p = paper();
    if (mods.ctrl) {
        if (key == 'y' || (key == 'z' && mods.shift)) turn_back(undone_, done_);
        else if (key == 'z') turn_back(done_, undone_);
        else if (key == '0') pad.camera.zoom_to(p.w / 2, p.h / 2, 1);
        return;
    }
    const Hand mid{.x = p.x + p.w / 2, .y = p.y + p.h / 2};
    switch (key) {
        case KEY_ESCAPE:
            if (again) break;
            if (open) unfold(Spot(*open));
            else close();
            break;
        case KEY_SPACE: space_ = true; break;
        case '=':
        case '+':
        case KEY_PAD_PLUS: zoom_by(1.25, mid); break;
        case '-':
        case KEY_PAD_MINUS: zoom_by(0.8, mid); break;
        case '[':
        case '{': size_by(-1); break;
        case ']':
        case '}': size_by(1); break;
        default: break;
    }
}

void Studio::key_up(uint32_t key) {
    if (key == KEY_SPACE) space_ = false;
}

void Studio::write(std::string_view text) {
    if (typing) typing->line.write(text);
}

void Studio::type(Spot spot, const std::string& text) { typing = Typing{spot, Line::of(text)}; }

// Is done with a name or a number, and keeps it or not. A brush cannot be without a name.
void Studio::end_typing(bool keep) {
    if (!typing) return;
    const Typing t = *std::exchange(typing, std::nullopt);
    if (!keep) return;
    if (t.spot.what == What::Title) {
        Recipe r = *make_;
        r.name = trimmed(t.line.text);
        if (!r.name.empty()) adopt(std::make_shared<const Recipe>(std::move(r)));
        return;
    }
    const Setting& s = settings()[t.spot.n];
    // The number may be less exact than the value is, so one that was not changed is not taken for it.
    if (const auto value = understood(s, t.line.text); value && t.line.text != bare(s, s.get(shown()))) set(t.spot.n, *value);
}

// The brush

Make Studio::reset() const {
    Recipe r = *subject_.origin;
    r.name = make_->name;  // a name is nothing that is reset
    return std::make_shared<const Recipe>(std::move(r));
}

// What a brush becomes if `f` changes the one of its two recipes whose settings are shown.
template <class F> Make Studio::changed(const Make& from, F f) const {
    Recipe whole = *from;
    if (second) {
        Recipe r = *whole.second;
        f(r);
        whole.second = std::make_shared<const Recipe>(std::move(r));
    } else f(whole);
    return std::make_shared<const Recipe>(std::move(whole));
}

void Studio::set(size_t setting, float value, uint64_t run) {
    change([&](Recipe& r) { put(r, settings()[setting], value); }, run);
}

// Changes the brush. That is a step of its own, unless the last change had the same number.
void Studio::adopt(Make next, uint64_t run) {
    if (*next == *make_) return;
    if (run == 0 || run != run_) done_.push_back({make_, section, second, scroll_});
    run_ = run;
    undone_.clear();
    take(std::move(next));
    if (*done_.back().make == *make_) done_.pop_back(), run_ = 0;  // it is as it was before
}

void Studio::take(Make next) {
    make_ = std::move(next);
    if (!make_->second) second = false;
    use(adapted(brush(), make_), pad.look().pressure);
    scroll_to(scroll_);
}

// Undoes the last change of `from`, and shows where it was made.
void Studio::turn_back(std::vector<Step>& from, std::vector<Step>& to) {
    if (from.empty() || std::holds_alternative<Painting>(hold_)) return;
    hold_ = Nothing{};  // the hand must not go on with what is undone
    run_ = 0;
    const Step s = std::move(from.back());
    from.pop_back();
    to.push_back({make_, s.section, s.second, s.scroll});
    if (section != s.section || second != s.second) open.reset();
    take(s.make);
    section = s.section;
    second = s.second && make_->second;
    scroll_to(s.scroll);
}

void Studio::use(Brush b, float pressure) { pad.use({std::move(b), pressure}); }

// Each step makes the brush bigger by the same part, but by one place at least.
void Studio::size_by(int steps) {
    Brush b = brush();
    for (int i = 0; i < std::abs(steps); i++) {
        const float next = float(std::round(double(b.size) * (steps > 0 ? 1.15 : 1 / 1.15)));
        b.size = std::clamp(next == b.size ? next + (steps > 0 ? 1.0f : -1.0f) : next, make_->least_size, make_->most_size);
    }
    use(std::move(b), pad.look().pressure);
}

bool Studio::differs(Section s) const {
    const Recipe& r = shown();
    if (s == Section::Shape && r.tip) return true;
    if (s == Section::Grain && r.grain) return true;
    if (s == Section::Pen && !(r.pressure == Bend())) return true;
    if (s == Section::Second && r.second) return true;
    return std::any_of(settings().begin(), settings().end(), [&](const Setting& t) {
        return t.section == s && (!second || counts_in_second(t)) && t.get(r) != t.get(plain());
    });
}

bool Studio::counts(Section s) const {
    return !second || std::any_of(settings().begin(), settings().end(), [&](const Setting& t) { return t.section == s && counts_in_second(t); });
}

// Pictures

Picture Studio::source(size_t n, bool grain) const { return n > 0 && n <= made_[grain] ? source_of(sources(grain)[n - 1].key) : nullptr; }

bool Studio::lacks_source() const { return open && open->what == What::Picture && made_[open->n] < sources(open->n == 1).size(); }

// Pictures from elsewhere can be chosen again as long as the studio is open.
void Studio::keep_found(const Picture& p, bool grain) {
    for (const Source& s : sources(grain))
        if (p->name() == s.name && source_of(s.key) == p) return;
    auto& all = found_[grain];
    if (std::find(all.begin(), all.end(), p) == all.end()) all.push_back(p);
}

void Studio::take_picture(Picture p) {
    const bool grain = wants_grain();
    keep_found(p, grain);
    change([&](Recipe& r) { (grain ? r.grain : r.tip) = p; });
}

// The end

void Studio::close() {
    lose_hand();
    end_typing(true);
    if (is_changed()) asks = true;
    else wants = Wants::Close;
    point();
}

void Studio::answer(size_t i) {
    asks = false;
    if (i < 2) wants = i == 0 ? Wants::Keep : Wants::Close;
    point();
}

void Studio::tick(uint64_t now_ns) {
    pad.tick(now_ns);
    // The app's own pictures are only made when somebody looks for one. That takes a moment, so it is done a few at a time.
    for (const auto end = std::chrono::steady_clock::now() + SLICE; lacks_source();) {
        const bool grain = open->n == 1;
        const std::span<const Source> all = sources(grain);
        const size_t from = made_[grain], many = std::min(AT_ONCE, all.size() - from);
        share_out(many, [&](size_t i) {
            const Picture p = source_of(all[from + i].key);
            grain ? p->grain() : p->tip();
        });
        made_[grain] += many;
        if (std::chrono::steady_clock::now() >= end) break;
    }
}

// What there is to see

std::optional<Studio::Spot> Studio::lit() const {
    if (const Sliding* s = std::get_if<Sliding>(&hold_)) return s->spot;
    if (std::holds_alternative<Bending>(hold_)) return hover && hover->what == What::Knot ? *hover : Spot{What::Square};
    if (std::holds_alternative<Painting>(hold_) || std::holds_alternative<Panning>(hold_)) return {};
    return hover;
}

bool Studio::Spot::is_setting() const {
    switch (what) {
        case What::Name:
        case What::Slider:
        case What::Number:
        case What::Switch:
        case What::List:
        case What::Choice: return true;
        default: return false;
    }
}

const char* Studio::idle() const {
    const auto on = lit();
    return on && on->is_setting() ? settings()[on->n].idle(shown()) : nullptr;
}

std::string Studio::words() const {
    const auto on = lit();
    if (!on && pointer_) return "Paint here to try the brush. The wheel looks closer, and the middle button or the space bar moves the paper.";
    if (on && on->is_setting()) return settings()[on->n].says;
    switch (on ? on->what : What::Blank) {
        case What::Undo: return "Takes back the last change of the brush. Ctrl+Z does that too.";
        case What::Redo: return "Makes that change again. Ctrl+Y does that too.";
        case What::Reset: return "Makes the brush what it was when you got it. You can undo this.";
        case What::Title: return "The name of the brush. Click it to give it another one.";
        case What::Copy: return "Saves this as another brush, beside the one you began with. That one stays as it was.";
        case What::Cancel: return "Closes the studio without saving the brush. Esc does that too.";
        case What::Done: return is_new() ? "Puts the new brush into the library and into your hand." : "Saves the brush and closes the studio.";
        case What::Which:
            return on->n == 0 ? "Shows the settings of the brush itself." : "Shows the settings of the second brush, which cuts into the first one.";
        case What::Section:
            if (!counts(Section(on->n))) return "The second brush goes along with the first one, so it has none of these settings.";
            if (differs(Section(on->n))) return "The dot says that something in here is not as in a new brush.";
            return "Everything in here is as in a new brush.";
        case What::Picture:
            return on->n == 0 ? "The tip is what the brush stamps along the stroke. Click it to choose another one."
                              : "The grain is a texture that the brush paints with. Click it to choose another one.";
        case What::Source: {
            const bool grain = wants_grain();
            if (on->n > 0) return sources(grain)[on->n - 1].name;
            return grain ? "No grain" : "Round. The settings below make it soft or flat.";
        }
        case What::Found: return found_[wants_grain()][on->n]->name();
        case What::FromFile:
            return wants_grain() ? "Takes any picture. The brush paints where it is bright."
                                 : "Takes any picture. The brush paints where it is dark, or where it is not see-through.";
        case What::FromCanvas: return "Takes what the marked layer has in the selected area, or all of the layer if no area is selected.";
        case What::Square:
        case What::Knot:
            return "What the brush makes of the pressure of the pen, from light on the left to firm on the right. Click the line to add a knot. "
                   "Drag one out to remove it.";
        case What::Straight: return "Makes the line straight again, so that the pressure counts as it is.";
        case What::AddSecond:
            return "The second brush goes the same way as this one and cuts into its paint. It can begin as any brush of the library.";
        case What::Other: return on->n == 0 ? "A new round brush" : subject_.others[on->n - 1]->name;
        case What::ToSecond: return "Shows the settings of the second brush. The buttons at the top left lead back.";
        case What::DropSecond: return "Goes on without the second brush. You can undo this.";
        case What::Size: return "How big the brush is. It stays that way when you are done.";
        case What::Opacity: return "How strong the brush is. It stays that way when you are done.";
        case What::Pressure:
            return pen_ ? "This is only for a mouse. Your pen tells by itself how hard it is pressed."
                        : "How hard the mouse presses on this paper. Use it to see what a pen would do.";
        case What::Clear: return "Takes all strokes off the paper.";
        case What::Examples: return "Clears the paper and shows some strokes in a size that fits the brush.";
        case What::Paper: return dark ? "Changes to white paper." : "Changes to dark paper.";
        default: return "A click on a number lets you type it. A double click on a name takes the setting back to what a new brush has.";
    }
}

Cursor Studio::cursor() const {
    if (std::holds_alternative<Panning>(hold_)) return Cursor::Move;
    if (hover) return hover->what == What::Knot ? Cursor::Move : Cursor::Arrow;
    return space_ ? Cursor::Move : Cursor::Cross;
}

std::optional<App::Ring> Studio::ring() const {
    if (!pointer_ || (is_holding() ? !std::holds_alternative<Painting>(hold_) : hover || space_)) return {};
    const double r = double(reach(brush(), tilt_)) * pad.camera.zoom;
    return r < 3 ? std::nullopt : std::optional(App::Ring{*pointer_, r});
}

// What the app has to do with it

void App::change_brush(const std::string& id) {
    if (const Set* in = library.set_of(id)) open_studio(id, in->id);
}

void App::make_brush(const std::string& set) { open_studio("", set); }

void App::open_studio(const std::string& id, const std::string& set) {
    const Entry* const e = library.find(id);
    const Make make = e ? e->origin : std::make_shared<const Recipe>();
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
        library.change(id, r);
        library.set_origin(id);
    } else if (studio->is_changed()) library.change(id, r);
    const Brush on_pad = studio->brush();
    Brush& b = *library.sliders(id);
    b.size = on_pad.size, b.opacity = on_pad.opacity, b.smooth = on_pad.smooth, b.hard = on_pad.hard, b.flow = on_pad.flow;
    if (id != from.id) say("“" + r.name + "” is in the library now, and in your hand");
    if (id != from.id || id == in_hand) take(id);
    if (id != from.id) show_brush(id);
}

}  // namespace app
