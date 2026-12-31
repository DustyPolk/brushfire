// The studio: a hand that changes brushes in it, and paints on its pad.
#include "app/studio.hpp"

#include <cmath>
#include <set>

#include "acting.hpp"
#include "app/faces.hpp"
#include "paint/sources.hpp"

using namespace app;
using paint::Bend;
using paint::Recipe;
using paint::Section;
using paint::Setting;
using On = Studio::Spot;
using W = Studio::What;

namespace {

size_t number_of(const char* key) {
    for (size_t i = 0; i < paint::settings().size(); i++)
        if (paint::settings()[i].key == std::string(key)) return i;
    FAIL("there is no setting " << key);
    return 0;
}

// An app with a studio, and a hand in it. Time goes by between what the hand does.
struct Bench {
    App a = small();
    uint64_t now = 1'000'000'000;

    explicit Bench(const std::string& id = "ink") {
        if (id == "new") a.make_brush(a.library.sets().front().id);
        else a.change_brush(id);
        rest();
    }
    Studio& s() {
        REQUIRE(a.studio);
        return *a.studio;
    }
    const Recipe& recipe() { return s().recipe(); }
    float value(const char* key) { return paint::settings()[number_of(key)].get(s().shown()); }

    Hand at(paint::Point p) { return {.x = p.x, .y = p.y, .at_ns = now}; }
    void wait(uint64_t ms) { now += ms * 1'000'000; }
    void tick() {
        wait(8);
        a.tick(now);
    }
    // Until all is painted that is to be painted.
    void rest() {
        for (int i = 0; i < 5000 && a.is_busy(); i++) tick();
        REQUIRE_FALSE(a.is_busy());
    }
    // Some way across a thing that can be pointed at.
    paint::Point on(On spot, double t = 0.5) {
        const auto f = s().where(spot);
        REQUIRE(f);
        return {(f->x + f->w * t) * a.scale, (f->y + f->h / 2) * a.scale};
    }
    // A place on the pad, as a part of its width and height.
    paint::Point pad(double x, double y) {
        const Frame f = s().paper();
        return {f.x + f.w * x, f.y + f.h * y};
    }
    void press(paint::Point p, Button b = Button::Left) { a.press(b, at(p)); }
    void release(paint::Point p, Button b = Button::Left) { a.release(b, at(p)); }
    void move(paint::Point from, paint::Point to, int steps = 10) {
        for (int i = 1; i <= steps; i++) {
            tick();
            a.follow(at({from.x + (to.x - from.x) * i / steps, from.y + (to.y - from.y) * i / steps}));
        }
    }
    void click(paint::Point p) {
        wait(1000);
        a.follow(at(p));
        press(p);
        wait(40);
        release(p);
    }
    void click(On spot, double t = 0.5) { click(on(spot, t)); }
    void click_twice(On spot) {
        const paint::Point p = on(spot);
        click(p);
        wait(100);
        press(p);
        wait(40);
        release(p);
    }
    void drag(paint::Point from, paint::Point to, Button b = Button::Left) {
        wait(1000);
        press(from, b);
        move(from, to);
        release(to, b);
    }
    void turn(paint::Point p, double notches) { a.wheel(0, notches, at(p)); }
    void type(const char* text) { a.write(text); }
    void key(uint32_t k, Mods mods = {}) {
        a.key(k, mods, false);
        a.key_up(k, {});
    }
    void open(Section section) { click(On{W::Section, size_t(section)}); }
    // Opens the section of a setting, and scrolls until its row can be reached.
    size_t find(const char* key) {
        const size_t n = number_of(key);
        open(paint::settings()[n].section);
        const Frame seen = s().frame(Studio::Panel::Settings);
        for (int i = 0; i < 100; i++) {
            const auto row = s().where({W::Name, n}) ? s().where({W::Name, n}) : s().where({W::Switch, n});
            REQUIRE(row);
            if (row->y + std::min(row->h, seen.h) <= seen.y + seen.h) break;
            wait(1000);
            turn({(seen.x + 4) * a.scale, (seen.y + 20) * a.scale}, -1);
            a.follow(at({1, 1}));
        }
        return n;
    }
    // Where on the slider of a setting the hand has to be for some place from 0 to 1.
    paint::Point on_slider(size_t n, double t) {
        const auto f = s().where({W::Slider, n});
        REQUIRE(f);
        return {(f->x + SLIDER_PAD + (f->w - 2 * SLIDER_PAD) * t) * a.scale, (f->y + f->h / 2) * a.scale};
    }
};

bool paints(const Pad& p) { return !p.drawing.layer().sheet.keys().empty(); }

// A sum over all pixels of the pad, which is another one if the picture is.
uint64_t print_of(const Pad& p) {
    uint64_t out = 1469598103934665603u;
    const paint::Sheet& sheet = p.drawing.layer().sheet;
    for (const paint::Key k : sheet.sorted_keys())
        for (const uint32_t v : sheet.tile(0, k)->pixels) out = (out ^ v) * 1099511628211u;
    return out;
}

// A picture with some marks on it, of any size.
paint::Picture marks(int side, const std::string& name) {
    std::vector<uint8_t> px(size_t(side) * size_t(side));
    for (size_t i = 0; i < px.size(); i++) px[i] = uint8_t(i % 7 == 0 ? 255 : i % 3 * 40);
    return std::make_shared<const paint::Gray>(side, side, std::move(px), name);
}

}  // namespace

TEST_CASE("the studio shows a brush with its strokes, and the drawing is left alone") {
    Bench b("ink");
    CHECK(b.recipe().name == "Ink");
    CHECK(paints(b.s().pad));
    CHECK_FALSE(b.s().is_changed());
    b.drag(b.pad(0.2, 0.5), b.pad(0.8, 0.5));
    CHECK(is_clean(b.a));
    CHECK_FALSE(b.a.is_unsaved());
}

TEST_CASE("every setting can be reached with a mouse and changed, and ends up in the library") {
    for (const Setting& setting : paint::settings()) {
        INFO(setting.key);
        Bench b("marker");
        const size_t n = b.find(setting.key);
        const float before = setting.get(b.recipe());
        if (setting.unit == paint::Unit::Switch) b.click(On{W::Switch, n});
        else if (setting.unit == paint::Unit::Choice) {
            if (b.s().where({W::List, n})) b.click(On{W::List, n});
            b.click(On{W::Choice, n, setting.choices.size() - 1});
        } else b.click(b.on_slider(n, before == setting.most ? 0 : 1));
        const float after = setting.get(b.recipe());
        CHECK(after != before);
        const bool at_end = after == setting.most || after == setting.least;
        CHECK(at_end);
        b.click(On{W::Done});
        CHECK_FALSE(b.a.studio);
        CHECK(setting.get(*b.a.library.find("marker")->brush.make) == after);
    }
}

TEST_CASE("a slider goes along with the hand, and one drag is one step back") {
    Bench b;
    const size_t n = b.find("fall_off");
    b.press(b.on_slider(n, 0));
    b.move(b.on_slider(n, 0), b.on_slider(n, 0.3));
    CHECK(b.value("fall_off") == 0.3f);
    b.move(b.on_slider(n, 0.3), b.on_slider(n, 0.8));
    CHECK(b.value("fall_off") == 0.8f);
    b.release(b.on_slider(n, 0.8));
    CHECK(b.s().can_undo());
    b.click(On{W::Undo});
    CHECK(b.value("fall_off") == 0);
    CHECK_FALSE(b.s().can_undo());
    CHECK_FALSE(b.s().is_changed());
    b.click(On{W::Redo});
    CHECK(b.value("fall_off") == 0.8f);
    CHECK_FALSE(b.s().can_redo());
}

TEST_CASE("a slider that is dragged back to where it was leaves nothing to undo") {
    Bench b;
    const size_t n = b.find("fall_off");
    b.press(b.on_slider(n, 0));
    b.move(b.on_slider(n, 0), b.on_slider(n, 0.5));
    b.move(b.on_slider(n, 0.5), b.on_slider(n, 0));
    b.release(b.on_slider(n, 0));
    CHECK_FALSE(b.s().can_undo());
}

TEST_CASE("the end of a slider can be dragged beyond the window") {
    Bench b;
    const size_t n = b.find("fall_off");
    b.press(b.on_slider(n, 0.5));
    b.a.follow(b.at({5000, -200}));
    CHECK(b.value("fall_off") == 1);
    b.a.follow(b.at({-50, 9000}));
    CHECK(b.value("fall_off") == 0);
}

TEST_CASE("a double click on the name or the slider takes a setting back to what a new brush has, in one step") {
    for (const W what : {W::Name, W::Slider}) {
        Bench b("ink");
        const size_t n = b.find("spacing");
        CHECK(b.value("spacing") == 0.25f);
        b.click_twice({what, n});
        CHECK(b.value("spacing") == Recipe{}.spacing);
        b.key('z', {.ctrl = true});
        CHECK(b.value("spacing") == 0.25f);
        CHECK_FALSE(b.s().can_undo());
    }
}

TEST_CASE("a new brush takes the pressure of a mouse from its speed") {
    Bench b("new");
    b.click(b.on_slider(b.find("pressure_size"), 1));
    b.click(On{W::Clear});
    // How wide a stroke is in the middle that takes so many steps from one side of the pad to the other.
    auto width = [&](double y, int steps) {
        b.wait(1000);
        b.press(b.pad(0.2, y));
        b.move(b.pad(0.2, y), b.pad(0.8, y), steps);
        b.release(b.pad(0.8, y));
        b.rest();
        const Frame f = b.s().paper();
        int out = 0;
        for (int64_t i = -30; i < 30; i++) out += b.s().pad.drawing.layer().sheet.pixel(int64_t(f.w * 0.5), int64_t(f.h * y) + i) != 0;
        return out;
    };
    CHECK(width(0.3, 400) > width(0.6, 10) + 5);
    // Other brushes lead there with a double click.
    Bench ink("ink");
    ink.click_twice({W::Name, ink.find("mouse_pressure")});
    CHECK(ink.value("mouse_pressure") == 1);
}

TEST_CASE("with Ctrl the wheel moves the slider that it is over by small steps, which are one step back") {
    Bench b;
    const size_t n = b.find("fall_off");
    b.a.follow(b.at(b.on_slider(n, 0.5)));
    b.a.key(KEY_CTRL, {.ctrl = true}, false);
    for (int i = 0; i < 5; i++) b.turn(b.on_slider(n, 0.5), 1);
    CHECK(b.value("fall_off") == 0.05f);
    b.turn(b.on_slider(n, 0.5), -2);
    CHECK(b.value("fall_off") == 0.03f);
    b.click(On{W::Undo});
    CHECK(b.value("fall_off") == 0);
    // A finger on a touchpad tells parts of a step.
    b.a.follow(b.at({1, 1}));
    for (int i = 0; i < 10; i++) b.turn(b.on_slider(n, 0.5), 0.25);
    CHECK(b.value("fall_off") == 0.02f);
}

TEST_CASE("the wheel scrolls the settings and moves none, wherever on them the pointer is") {
    Bench b;
    b.open(Section::Shape);
    const Frame f = b.s().frame(Studio::Panel::Settings);
    const paint::Point mid = b.on_slider(number_of("hardness"), 0.5);
    const Recipe before = b.recipe();
    b.a.follow(b.at(mid));
    double last = -1;
    for (int i = 0; i < 40; i++) {
        last = b.s().scroll();
        b.turn(mid, -1);
    }
    CHECK(last > 0);
    CHECK(b.s().scroll() == last);  // it is at the end
    CHECK(last == doctest::Approx(b.s().settings_h() - f.h));
    CHECK(b.recipe() == before);
    for (int i = 0; i < 40; i++) b.turn(mid, 1);
    CHECK(b.s().scroll() == 0);
}

TEST_CASE("a click on a number lets the user type one") {
    Bench b;
    const size_t n = b.find("fall_off");
    auto typed = [&](const char* text, uint32_t end) {
        b.click(On{W::Number, n});
        REQUIRE(b.s().typing);
        b.type(text);
        b.key(end);
        CHECK_FALSE(b.s().typing);
        return b.value("fall_off");
    };
    CHECK(typed("35", KEY_ENTER) == 0.35f);
    CHECK(typed("40 %", KEY_TAB) == 0.4f);
    CHECK(typed("35,5", KEY_ENTER) == 0.355f);
    CHECK(typed("80", KEY_ESCAPE) == 0.355f);
    CHECK(typed("much", KEY_ENTER) == 0.355f);
    CHECK(typed("900", KEY_ENTER) == 1);
    CHECK(b.a.studio);  // Enter and Escape were only for the number
    // The hand goes on with something else.
    b.click(On{W::Number, n});
    b.type("12");
    b.click(On{W::Section, size_t(Section::Taper)});
    CHECK(b.value("fall_off") == 0.12f);
    CHECK(b.s().section == Section::Taper);
}

TEST_CASE("a number that is not changed keeps the digits that are not shown") {
    Bench b;
    const size_t n = b.find("spacing");
    const Setting& s = paint::settings()[n];
    b.press(b.on_slider(n, 0.4));
    b.release(b.on_slider(n, 0.4));
    const float before = s.get(b.recipe());
    b.click(On{W::Number, n});
    b.key(KEY_ENTER);
    CHECK(s.get(b.recipe()) == before);
}

TEST_CASE("a negative number can be typed where the setting goes both ways") {
    Bench b;
    const size_t n = b.find("pressure_opacity");
    b.click(On{W::Number, n});
    b.type("-10");
    b.key(KEY_ENTER);
    CHECK(b.value("pressure_opacity") == -0.1f);
}

TEST_CASE("what is typed is no command") {
    Bench b;
    const float size = b.s().brush().size;
    b.click(On{W::Number, b.find("fall_off")});
    for (const char* k : {"[", "]", "+", "-", " ", "5"}) {
        b.key(uint8_t(k[0]));
        b.type(k);
    }
    CHECK(b.s().brush().size == size);
    CHECK(b.s().pad.camera.zoom == 1);
    CHECK(b.s().typing->line.text == "[]+- 5");
}

TEST_CASE("keys with Ctrl are for what is typed, and not for the brush") {
    Bench b;
    b.click(b.on_slider(b.find("fall_off"), 1));
    b.click(On{W::Title});
    b.type("Wet sotf");
    b.key(KEY_BACKSPACE, {.ctrl = true});
    b.type("ink");
    for (const char key : std::string("zyxc0")) b.key(uint8_t(key), {.ctrl = true});
    CHECK(b.value("fall_off") == 1);
    b.key(KEY_ENTER);
    CHECK(b.recipe().name == "Wet ink");
}

TEST_CASE("few choices are buttons, and many are in a list that opens") {
    Bench b("ink");
    const size_t few = b.find("glaze"), many = b.find("blend_mode");
    CHECK_FALSE(b.s().where({W::List, few}));
    b.click(On{W::Choice, few, size_t(paint::Glaze::Heavy)});
    CHECK(b.recipe().glaze == paint::Glaze::Heavy);
    CHECK_FALSE(b.s().where({W::Choice, many, 1}));
    b.click(On{W::List, many});
    b.click(On{W::Choice, many, size_t(paint::Tone::Screen)});
    CHECK(b.recipe().tone == paint::Tone::Screen);
    // It stays open, so that one after the other can be tried, until it is closed.
    CHECK(b.s().where({W::Choice, many, 1}));
    b.click(On{W::List, many});
    CHECK_FALSE(b.s().where({W::Choice, many, 1}));
    b.click(On{W::List, many});
    b.key(KEY_ESCAPE);
    CHECK_FALSE(b.s().where({W::Choice, many, 1}));
    CHECK(b.a.studio);
}

TEST_CASE("a list that opens is in sight as a whole if there is room") {
    Bench b("ink");
    b.a.resize(900, 600, 1);
    const size_t n = b.find("burnt_mode");
    b.click(On{W::List, n});
    const Frame f = b.s().frame(Studio::Panel::Settings), end = *b.s().where({W::Choice, n, paint::settings()[n].choices.size() - 1});
    CHECK(end.y >= f.y);
    CHECK(end.y + end.h <= f.y + f.h);
}

TEST_CASE("the bottom line says what the thing under the pointer does, and why it does nothing") {
    Bench b("ink");
    const std::string nothing = b.s().words();
    for (const char* key : {"taper_start", "taper_size"}) {
        const size_t n = b.find(key);
        for (const W what : {W::Slider, W::Number, W::Name}) {
            b.a.follow(b.at(b.on({what, n}, 0.2)));
            CHECK(b.s().words() == paint::settings()[n].says);
        }
    }
    CHECK_FALSE(b.s().idle().empty());  // without a length the size of the ends means nothing
    b.click(b.on_slider(number_of("taper_start"), 0.5));
    b.a.follow(b.at(b.on({W::Slider, number_of("taper_size")})));
    CHECK(b.s().idle().empty());
    b.a.follow(b.at(b.pad(0.5, 0.5)));
    CHECK(b.s().words().starts_with("Paint here"));
    // Whatever can be pointed at says something.
    std::set<std::string> said;
    for (size_t i = 0; i < size_t(paint::SECTIONS); i++) {
        b.open(Section(i));
        for (const Studio::Panel p : {Studio::Panel::Bar, Studio::Panel::Sections, Studio::Panel::Settings, Studio::Panel::Foot})
            for (const Studio::Part& part : b.s().parts(p)) {
                b.s().hover = part.spot;
                if (part.spot.what != W::Heading) CHECK(b.s().words() != nothing);
                said.insert(b.s().words());
            }
    }
    CHECK(said.size() > paint::settings().size() / 2);
}

TEST_CASE("the bottom line says when the color in use has nothing that a setting could change") {
    auto why = [](uint32_t rgb, const char* key, float seconds = 0) {
        Bench b;
        b.a.studio.reset();
        b.a.choose(rgb);
        b.a.second = look::Hsv::of(0x3060ff, {});
        Recipe r = *b.a.brush().make;
        r.stamp_second = seconds;
        b.a.library.change(b.a.in_hand, r);
        b.a.change_brush(b.a.in_hand);
        b.a.follow(b.at(b.on({W::Name, b.find(key)}, 0.2)));
        return b.s().idle();
    };
    for (const char* key : {"stamp_hue", "stamp_saturation", "stroke_hue", "pressure_hue"})
        for (uint32_t gray : {0x000000, 0xffffff, 0x808080}) CHECK(why(gray, key).find("have no hue") != std::string::npos);
    CHECK(why(0xc04020, "stamp_hue").empty());
    CHECK(why(0x000000, "stamp_lightness").empty());
    CHECK(why(0x000000, "stamp_hue", 0.5f).empty());  // some stamps get the hue of the second color
}

TEST_CASE("the bottom line says when a mouse cannot do what a setting goes by") {
    Bench b("ink");
    auto why = [&](const char* key, std::optional<float> pressure = {}) {
        Hand h = b.at(b.on({W::Name, b.find(key)}, 0.2));
        h.pressure = pressure;
        b.a.follow(h);
        return b.s().idle();
    };
    CHECK(why("tilt_size").find("needs a pen") != std::string::npos);
    CHECK(why("pressure_size").find("A mouse presses fully") != std::string::npos);
    b.a.follow(b.at(b.on({W::Square}, 0.2)));
    CHECK(b.s().idle().find("A mouse presses fully") != std::string::npos);
    CHECK(why("speed_size").empty());
    // A pen can do all of that, but the speed does not stand in for its pressure.
    CHECK(why("tilt_size", 0.0f).empty());
    CHECK(why("pressure_size", 0.0f).empty());
    CHECK_FALSE(why("mouse_pressure", 0.0f).empty());
    CHECK(why("mouse_pressure").empty());
    b.click(b.on_slider(number_of("mouse_pressure"), 1));
    CHECK(why("pressure_size").empty());
    CHECK_FALSE(why("tilt_size").empty());
    // What the brush is like comes first.
    CHECK(why("grain_depth_tilt") == "Does nothing now. The brush has no grain.");
}

TEST_CASE("the smoothing and the second brush are called the same wherever they are named") {
    Bench b("ink");
    CHECK(BarFace::of(b.a).label(What::Smooth) == "Smoothing 10%");
    CHECK(std::string(paint::settings()[number_of("smoothing")].name) == "Smoothing");
    CHECK(std::string(paint::name_of(Section::Second)) == "Second brush");
}

TEST_CASE("sections with something of their own are marked") {
    Bench b("new");
    for (size_t i = 0; i < size_t(paint::SECTIONS); i++) CHECK_FALSE(b.s().differs(Section(i)));
    b.click(b.on_slider(b.find("taper_start"), 0.5));
    for (size_t i = 0; i < size_t(paint::SECTIONS); i++) CHECK(b.s().differs(Section(i)) == (Section(i) == Section::Taper));
}

TEST_CASE("the smallest and the largest size cannot pass each other") {
    Bench b("ink");
    const size_t least = b.find("least_size"), most = number_of("most_size");
    b.click(b.on_slider(most, 0.3));
    const float cap = b.recipe().most_size;
    CHECK(b.s().brush().size <= cap);
    b.press(b.on_slider(least, 0));
    b.move(b.on_slider(least, 0), b.on_slider(least, 0.6));
    CHECK(b.recipe().least_size == b.recipe().most_size);
    CHECK(b.recipe().least_size > cap);
    b.move(b.on_slider(least, 0.6), b.on_slider(least, 0));
    CHECK(b.recipe().least_size == 1);
    CHECK(b.recipe().most_size == cap);  // it was only pushed
    b.release(b.on_slider(least, 0));
}

// Tips and grains

TEST_CASE("a tip or a grain is chosen from a list of pictures") {
    for (const bool grain : {false, true}) {
        Bench b("ink");
        b.open(grain ? Section::Grain : Section::Shape);
        const std::span<const paint::Source> all = grain ? paint::grain_sources() : paint::tip_sources();
        CHECK_FALSE(b.s().where({W::Source, 1}));
        b.click(On{W::Picture, size_t(grain)});
        b.rest();
        for (size_t i = 1; i <= all.size(); i++) CHECK(b.s().source(i, grain));
        b.click(On{W::Source, 2});
        const paint::Picture now = grain ? b.recipe().grain : b.recipe().tip;
        REQUIRE(now);
        CHECK(now == paint::source_of(all[1].key));
        CHECK(b.s().words() == all[1].name);
        b.click(On{W::Source, 0});
        CHECK_FALSE((grain ? b.recipe().grain : b.recipe().tip));
        b.click(On{W::Undo});
        CHECK((grain ? b.recipe().grain : b.recipe().tip) == now);
    }
}

TEST_CASE("a picture from a file or from the canvas is wished for, and stays among the choices") {
    Bench b("ink");
    b.open(Section::Shape);
    b.click(On{W::Picture, 0});
    b.click(On{W::FromFile});
    CHECK(b.a.wish == Wish::OpenPicture);
    b.a.wish = Wish::Nothing;
    b.s().take_picture(marks(20, "Leaf"));
    CHECK(b.recipe().tip->name() == "Leaf");
    b.click(On{W::Source, 0});
    CHECK_FALSE(b.recipe().tip);
    b.click(On{W::Found, 0});
    CHECK(b.recipe().tip->name() == "Leaf");
    b.click(On{W::FromCanvas});
    CHECK(b.a.wish == Wish::CutPicture);
    b.a.wish = Wish::Nothing;
    // For the grain it is the same.
    b.open(Section::Grain);
    b.click(On{W::Picture, 1});
    b.click(On{W::FromFile});
    CHECK(b.a.wish == Wish::OpenPicture);
    b.s().take_picture(marks(32, "Bark"));
    CHECK(b.recipe().grain->name() == "Bark");
    CHECK(b.recipe().tip->name() == "Leaf");
}

TEST_CASE("while a file is picked the studio waits, and Escape ends the picking and not the studio") {
    Bench b("ink");
    b.open(Section::Shape);
    b.click(On{W::Picture, 0});
    b.click(On{W::FromFile});
    b.a.wish = Wish::Nothing;
    b.a.go_away(true);
    const Recipe before = b.recipe();
    b.click(On{W::Source, 1});
    CHECK(b.recipe() == before);
    b.key(KEY_ESCAPE);
    CHECK(b.a.wish == Wish::StopPicking);
    b.a.go_away(false);
    b.click(On{W::Source, 1});
    CHECK(b.recipe().tip);
}

// The line for the pressure

TEST_CASE("the line for the pressure gets a knot where it is clicked, which goes along with the hand") {
    Bench b("new");
    b.open(Section::Pen);
    const Frame q = *b.s().where({W::Square});
    auto in = [&](double x, double y) { return paint::Point{q.x + q.w * x, q.y + q.h * (1 - y)}; };
    b.press(in(0.5, 0.5));
    b.move(in(0.5, 0.5), in(0.5, 0.8));
    b.release(in(0.5, 0.8));
    REQUIRE(b.recipe().pressure.knots().size() == 3);
    CHECK(b.recipe().pressure.knots()[1].x == doctest::Approx(0.5).epsilon(0.02));
    CHECK(b.recipe().pressure.knots()[1].y == doctest::Approx(0.8).epsilon(0.02));
    // It cannot get past the others.
    b.drag(in(0.5, 0.8), in(1.05, 0.8));
    REQUIRE(b.recipe().pressure.knots().size() == 3);
    CHECK(b.recipe().pressure.knots()[1].x < 1);
    // Far from the line nothing happens.
    const Bend before = b.recipe().pressure;
    b.click(in(0.8, 0.1));
    CHECK(b.recipe().pressure == before);
    b.click(On{W::Straight});
    CHECK(b.recipe().pressure == Bend());
    b.click(On{W::Undo});
    CHECK(b.recipe().pressure == before);
}

TEST_CASE("a knot goes away when it is dragged out or clicked twice, but two always stay") {
    Bench b("new");
    b.open(Section::Pen);
    const Frame q = *b.s().where({W::Square});
    auto in = [&](double x, double y) { return paint::Point{q.x + q.w * x, q.y + q.h * (1 - y)}; };
    b.drag(in(0.5, 0.5), in(0.5, 0.8));
    b.press(in(0.5, 0.8));
    b.wait(1000);
    b.a.follow(b.at({q.x + q.w + 200, q.y + q.h / 2}));
    CHECK(b.recipe().pressure.knots().size() == 2);
    // As long as it is held it can still come back.
    b.a.follow(b.at(in(0.5, 0.7)));
    CHECK(b.recipe().pressure.knots().size() == 3);
    b.release(in(0.5, 0.7));
    b.click_twice({W::Knot, 1});
    CHECK(b.recipe().pressure.knots().size() == 2);
    b.click_twice({W::Knot, 0});
    CHECK(b.recipe().pressure.knots().size() == 2);
    b.drag(in(0, 0), {q.x - 300, q.y + 900});
    CHECK(b.recipe().pressure.knots().size() == 2);
}

TEST_CASE("the line for the pressure takes no more knots than it can have") {
    Bench b("new");
    b.open(Section::Pen);
    const Frame q = *b.s().where({W::Square});
    for (int i = 1; i < 20; i++) b.click({q.x + q.w * i / 20, q.y + q.h * (1 - i / 20.0)});
    CHECK(b.recipe().pressure.knots().size() == Bend::MOST);
}

// The second brush

TEST_CASE("a second brush is added, changed by itself, and taken out") {
    Bench b("ink");
    CHECK_FALSE(b.s().where({W::Which, 1}));
    b.open(Section::Second);
    b.click(On{W::AddSecond});
    size_t pencil = 0;
    for (size_t i = 0; i < b.s().others().size(); i++)
        if (b.s().others()[i]->name == "Pencil") pencil = i + 1;
    b.click(On{W::Other, pencil});
    REQUIRE(b.recipe().second);
    CHECK(b.recipe().second->name == "Pencil");
    CHECK_FALSE(b.s().second);
    b.click(On{W::ToSecond}, 0.3);
    CHECK(b.s().second);
    const float own = b.recipe().spacing;
    b.click(b.on_slider(b.find("spacing"), 1));
    CHECK(b.recipe().second->spacing == 3);
    CHECK(b.recipe().spacing == own);
    // The two buttons lead from one to the other.
    b.click(On{W::Which, 0});
    CHECK(b.value("spacing") == own);
    b.click(On{W::Which, 1});
    CHECK(b.value("spacing") == 3);
    b.click(On{W::Which, 0});
    b.open(Section::Second);
    b.click(On{W::DropSecond});
    CHECK_FALSE(b.recipe().second);
    CHECK_FALSE(b.s().where({W::Which, 1}));
}

TEST_CASE("the second brush only has the settings that count for it") {
    Bench b("ink");
    b.open(Section::Second);
    b.click(On{W::AddSecond});
    b.click(On{W::Other, 0});
    b.click(On{W::Which, 1});
    for (size_t i = 0; i < size_t(paint::SECTIONS); i++) {
        const Section section = b.s().section;
        b.open(Section(i));
        if (!b.s().counts(Section(i))) {
            CHECK(b.s().section == section);  // that one cannot be opened
            continue;
        }
        CHECK(b.s().section == Section(i));
        for (const Studio::Part& p : b.s().parts(Studio::Panel::Settings))
            if (p.spot.what == W::Slider || p.spot.what == W::Switch) CHECK(paint::counts_in_second(paint::settings()[p.spot.n]));
    }
    CHECK_FALSE(b.s().counts(Section::Second));
    // Its tip can stay upright on the screen, but the sliders of the brush are for both.
    b.open(Section::Limits);
    CHECK(b.s().where({W::Switch, number_of("upright")}));
    CHECK_FALSE(b.s().where({W::Slider, number_of("size")}));
}

TEST_CASE("a second brush can be made of one that erases or blends, and then all that is shown for it works") {
    for (const char* name : {"Eraser", "Blend"}) {
        Bench b("ink");
        b.open(Section::Second);
        b.click(On{W::AddSecond});
        for (size_t i = 0; i < b.s().others().size(); i++)
            if (b.s().others()[i]->name == name) {
                b.click(On{W::Other, i + 1});
                break;
            }
        REQUIRE(b.recipe().second);
        b.click(On{W::Which, 1});
        const size_t flow = b.find("flow");
        b.a.follow(b.at(b.on(On{W::Name, flow}, 0.2)));
        CHECK(b.s().idle().empty());
        b.a.follow(b.at(b.on(On{W::Choice, number_of("glaze"), 0})));
        CHECK(b.s().idle().empty());
    }
}

TEST_CASE("a second brush of a brush that is chosen as one is left behind") {
    Bench b("ink");
    b.open(Section::Second);
    b.click(On{W::AddSecond});
    b.click(On{W::Other, 1});
    b.click(On{W::Done});
    b.a.change_brush("pencil");
    b.open(Section::Second);
    b.click(On{W::AddSecond});
    for (size_t i = 0; i < b.s().others().size(); i++)
        if (b.s().others()[i]->name == "Ink") {
            b.click(On{W::Other, i + 1});
            break;
        }
    REQUIRE(b.recipe().second);
    CHECK(b.recipe().second->name == "Ink");
    CHECK_FALSE(b.recipe().second->second);
}

// Undo, Reset and the name

TEST_CASE("undo and redo go by keys as well, and show where the change was") {
    Bench b("ink");
    b.click(b.on_slider(b.find("fall_off"), 1));
    b.click(b.on_slider(b.find("tilt_from"), 1));
    const double low = b.s().scroll();
    b.open(Section::Color);
    b.key('z', {.ctrl = true});
    CHECK(b.recipe().tilt_from == 30);
    CHECK(b.s().section == Section::Pen);
    CHECK(b.s().scroll() == low);
    b.key('z', {.ctrl = true});
    CHECK(b.recipe().fall_off == 0);
    CHECK(b.s().section == Section::Stroke);
    b.key('y', {.ctrl = true});
    b.key('z', {.ctrl = true, .shift = true});
    CHECK(b.recipe().fall_off == 1);
    CHECK(b.recipe().tilt_from == 60);
    // A new change takes the way forward away.
    b.key('z', {.ctrl = true});
    b.click(b.on_slider(b.find("fall_off"), 0));
    CHECK_FALSE(b.s().can_redo());
}

TEST_CASE("undo while a slider is held lets go of it") {
    Bench b("ink");
    const size_t n = b.find("fall_off");
    b.press(b.on_slider(n, 0));
    b.move(b.on_slider(n, 0), b.on_slider(n, 0.5));
    b.key('z', {.ctrl = true});
    CHECK(b.value("fall_off") == 0);
    b.move(b.on_slider(n, 0.5), b.on_slider(n, 0.9));
    b.release(b.on_slider(n, 0.9));
    CHECK(b.value("fall_off") == 0);
}

TEST_CASE("Reset leads back to how the brush came, and can be undone") {
    Bench b("ink");
    CHECK_FALSE(b.s().can_reset());
    b.click(b.on_slider(b.find("fall_off"), 1));
    b.click(On{W::Done});
    b.a.change_brush("ink");
    b.rest();
    REQUIRE(b.s().can_reset());
    b.click(On{W::Title});
    b.type("Mine");
    b.key(KEY_ENTER);
    b.click(On{W::Reset});
    CHECK(b.recipe().fall_off == 0);
    CHECK(b.recipe().name == "Mine");  // the name is not reset
    CHECK_FALSE(b.s().can_reset());
    b.click(On{W::Undo});
    CHECK(b.recipe().fall_off == 1);
}

TEST_CASE("a click on the name lets the user type another one") {
    Bench b("ink");
    b.click(On{W::Title});
    b.type("  Soft lines ");
    b.key(KEY_ENTER);
    CHECK(b.recipe().name == "Soft lines");
    b.click(On{W::Title});
    b.type(" ");
    b.key(KEY_ENTER);
    CHECK(b.recipe().name == "Soft lines");  // a brush is never without one
    b.click(On{W::Title});
    b.type("Nothing");
    b.key(KEY_ESCAPE);
    CHECK(b.recipe().name == "Soft lines");
    b.click(On{W::Done});
    CHECK(b.a.library.find("ink")->brush.make->name == "Soft lines");
}

// Done, Save as new and Cancel

TEST_CASE("Done keeps the brush as it is on the pad") {
    Bench b("ink");
    b.click(b.on_slider(b.find("hardness"), 0.4));
    b.a.follow(b.at(b.pad(0.5, 0.5)));
    for (int i = 0; i < 4; i++) b.key(']');
    const paint::Brush on_pad = b.s().brush();
    b.click(On{W::Done});
    CHECK_FALSE(b.a.studio);
    CHECK(b.a.in_hand == "ink");
    const paint::Brush& held = b.a.brush();
    CHECK(held.size == on_pad.size);
    CHECK(held.opacity == on_pad.opacity);
    CHECK(held.hard == 0.4f);
    CHECK(held.make->hard == 0.4f);
    CHECK(*held.make == *on_pad.make);
}

TEST_CASE("the studio begins with the sliders of the brush as the hand has them") {
    App a = small();
    set(a, paint::Tool::Ink).hard = 0.2f;
    set(a, paint::Tool::Ink).size = 77;
    a.change_brush("ink");
    CHECK(a.studio->recipe().hard == 0.2f);
    CHECK(a.studio->brush().size == 77);
    CHECK_FALSE(a.studio->is_changed());
    // Nothing was done to it, so the brush stays the one that came with the app.
    const paint::Point at{a.studio->where({W::Done})->x + 5, a.studio->where({W::Done})->y + 5};
    click(a, at.x, at.y);
    CHECK_FALSE(a.studio);
    CHECK_FALSE(a.library.find("ink")->is_changed());
    CHECK(a.library.find("ink")->brush.hard == 0.2f);
}

TEST_CASE("Save as new puts another brush beside the first one, which stays as it was") {
    Bench b("ink");
    const Recipe before = b.recipe();
    b.click(b.on_slider(b.find("fall_off"), 1));
    b.click(On{W::Copy});
    CHECK_FALSE(b.a.studio);
    CHECK(b.a.library.find("ink")->brush.make->fall_off == before.fall_off);
    CHECK(b.a.in_hand != "ink");
    CHECK(b.a.brush().make->fall_off == 1);
    CHECK(b.a.brush().make->name != "Ink");
    const std::vector<std::string>& in = b.a.library.set_of("ink")->brushes;
    const size_t at = size_t(std::find(in.begin(), in.end(), "ink") - in.begin());
    CHECK(in[at + 1] == b.a.in_hand);
    CHECK(says(b.a, "in the library"));
    // That is where its own way back leads to.
    b.a.change_brush(b.a.in_hand);
    CHECK_FALSE(b.s().can_reset());
}

TEST_CASE("Save as new keeps a name that the user has chosen") {
    Bench b("ink");
    b.click(On{W::Title});
    b.type("Quill");
    b.click(On{W::Copy});
    CHECK(b.a.brush().make->name == "Quill");
    CHECK(b.a.library.find("ink")->brush.make->name == "Ink");
}

TEST_CASE("the note of a brush stays with a copy that has another name, but not with one that is another brush") {
    for (const bool changed : {false, true}) {
        Bench b("sharp-hard-pencil");
        const std::string note = b.recipe().note;
        REQUIRE_FALSE(note.empty());
        b.click(On{W::Title});
        b.type("Mine");
        b.key(KEY_ENTER);
        if (changed) b.click(b.on_slider(b.find("fall_off"), 1));
        b.click(On{W::Copy});
        CHECK(b.a.brush().make->name == "Mine");
        CHECK(b.a.brush().make->note == (changed ? "" : note));
        CHECK(b.a.library.find("sharp-hard-pencil")->brush.make->note == note);
    }
}

TEST_CASE("a new brush goes into its set and into the hand") {
    Bench b("new");
    CHECK(b.s().is_new());
    CHECK_FALSE(b.s().where({W::Copy}));
    b.click(b.on_slider(b.find("fall_off"), 1));
    b.click(On{W::Done});
    CHECK(b.a.library.sets().front().brushes.front() == b.a.in_hand);
    CHECK(b.a.brush().make->fall_off == 1);
}

TEST_CASE("Cancel closes the studio, but asks first if something was changed") {
    for (const bool by_key : {false, true}) {
        Bench b("ink");
        const Recipe before = b.recipe();
        auto cancel = [&] { by_key ? b.key(KEY_ESCAPE) : b.click(On{W::Cancel}); };
        b.click(b.on_slider(b.find("fall_off"), 1));
        cancel();
        REQUIRE(b.a.studio);
        CHECK(b.s().asks);
        // Nothing else works until there is an answer.
        b.click(On{W::Undo});
        CHECK(b.recipe().fall_off == 1);
        by_key ? b.key(KEY_ESCAPE) : b.click(On{W::Answer, 2});
        CHECK_FALSE(b.s().asks);
        cancel();
        b.click(On{W::Answer, 1});
        CHECK_FALSE(b.a.studio);
        CHECK(*b.a.library.find("ink")->brush.make == before);
        b.a.change_brush("ink");
        cancel();
        CHECK_FALSE(b.a.studio);  // nothing to ask about
    }
}

TEST_CASE("the hand lets go of everything when the question comes") {
    Bench b("ink");
    const size_t n = b.find("spacing");
    b.press(b.on_slider(n, 0.2));
    b.move(b.on_slider(n, 0.2), b.on_slider(n, 0.6));
    b.key(KEY_ESCAPE);
    CHECK(b.s().asks);
    const float then = b.value("spacing");
    b.move(b.on_slider(n, 0.6), b.on_slider(n, 0.9));
    b.release(b.on_slider(n, 0.9));
    CHECK(b.value("spacing") == then);
    CHECK(b.s().asks);
}

TEST_CASE("the question can also save the brush") {
    Bench b("ink");
    b.click(b.on_slider(b.find("fall_off"), 1));
    b.key(KEY_ESCAPE);
    b.key(KEY_ENTER);
    CHECK_FALSE(b.a.studio);
    CHECK(b.a.library.find("ink")->brush.make->fall_off == 1);
}

TEST_CASE("Enter does not close the studio") {
    Bench b("ink");
    b.key(KEY_ENTER);
    CHECK(b.a.studio);
}

TEST_CASE("whoever leaves the app is asked about the brush before the drawing") {
    Bench b("ink");
    b.click(b.on_slider(b.find("fall_off"), 1));
    b.a.leave_for(Next::Quit);
    CHECK(b.s().asks);
    b.click(On{W::Answer, 2});
    CHECK(b.a.studio);
    CHECK(b.a.wish == Wish::Nothing);
    b.a.leave_for(Next::Quit);
    b.click(On{W::Answer, 0});
    CHECK_FALSE(b.a.studio);
    CHECK(b.a.wish == Wish::Quit);
    CHECK(b.a.library.find("ink")->brush.make->fall_off == 1);
}

TEST_CASE("a brush that is being changed when the session ends becomes a new one") {
    Bench b("ink");
    b.click(b.on_slider(b.find("fall_off"), 1));
    const size_t before = b.a.library.sets().front().brushes.size();
    b.a.let_go();
    CHECK_FALSE(b.a.studio);
    CHECK(b.a.library.sets().front().brushes.size() == before + 1);
    CHECK(b.a.library.find("ink")->brush.make->fall_off == 0);
    CHECK(b.a.brush().make->fall_off == 1);
}

TEST_CASE("a brush that is gone from the library by the time it is saved comes back as a new one") {
    for (const bool ends : {false, true}) {
        Bench b("pencil");
        b.click(b.on_slider(b.find("spacing"), 1));
        b.a.library.remove("pencil");  // as another window of the app may do, which has the same library
        if (ends) b.a.let_go();
        else b.click(On{W::Done});
        CHECK_FALSE(b.a.studio);
        CHECK(b.a.brush().make->name == "Pencil");
        CHECK(b.a.brush().make->spacing == 3);
    }
}

TEST_CASE("no key of the app does anything behind the studio") {
    Bench b("ink");
    const std::string hand = b.a.in_hand;
    for (uint32_t k = ' '; k < 127; k++) b.key(k);
    for (const uint32_t k : {KEY_F11, KEY_TAB, KEY_HOME, KEY_DELETE, KEY_BACKSPACE, KEY_ENTER}) b.key(k);
    for (const char k : std::string("nosevxcaidejtghl0123456789")) b.key(uint8_t(k), {.ctrl = true});
    CHECK(b.a.studio);
    CHECK(b.a.wish == Wish::Nothing);
    CHECK(b.a.in_hand == hand);
    CHECK(b.a.camera == paint::Camera{});
    CHECK(b.a.draws == Draws::Free);
    CHECK(b.a.drawing.layers().size() == 1);
    CHECK_FALSE(b.a.drawing.area());
    CHECK_FALSE(b.s().is_changed());
}

// The pad

TEST_CASE("the strokes on the pad are painted again when the brush changes, and come back with it") {
    Bench b("ink");
    const uint64_t first = print_of(b.s().pad);
    b.click(b.on_slider(b.find("hardness"), 0));
    b.rest();
    CHECK(print_of(b.s().pad) != first);
    b.click(On{W::Undo});
    b.rest();
    CHECK(print_of(b.s().pad) == first);
}

TEST_CASE("while a slider moves the pad keeps changing") {
    Bench b("ink");
    const size_t n = b.find("hardness");
    std::set<uint64_t> seen;
    b.press(b.on_slider(n, 1));
    for (int i = 0; i <= 200; i++) {
        b.a.follow(b.at(b.on_slider(n, 1 - i / 200.0)));
        b.tick();
        seen.insert(b.s().pad.no);
    }
    b.release(b.on_slider(n, 0));
    CHECK(seen.size() > 3);  // on a fast computer there are many more
}

TEST_CASE("the hand paints on the pad with the color it has, and its strokes change with the brush") {
    Bench b("marker");
    b.click(On{W::Clear});
    b.rest();
    CHECK_FALSE(paints(b.s().pad));
    b.drag(b.pad(0.2, 0.5), b.pad(0.8, 0.5));
    b.rest();
    const uint64_t first = print_of(b.s().pad);
    CHECK(paints(b.s().pad));
    const paint::Point mid = b.s().pad.camera.to_canvas(b.s().paper().w / 2, b.s().paper().h / 2);
    CHECK(b.s().pad.drawing.pixel(int64_t(mid.x), int64_t(mid.y)) != 0);
    b.click(On{W::Opacity}, 0.9);
    b.rest();
    CHECK(print_of(b.s().pad) != first);
    CHECK(paints(b.s().pad));
    CHECK_FALSE(b.s().can_undo());  // the sliders below the pad are no change of the brush
}

TEST_CASE("the pressure slider is for the strokes of the mouse, and not for those of a pen") {
    Bench b("ink");
    b.click(On{W::Clear});
    b.drag(b.pad(0.2, 0.5), b.pad(0.8, 0.5));
    b.rest();
    const uint64_t firm = print_of(b.s().pad);
    b.click(On{W::Pressure}, 0.4);
    b.rest();
    CHECK(print_of(b.s().pad) != firm);
    b.click_twice({W::Pressure});
    b.rest();
    CHECK(print_of(b.s().pad) == firm);
    b.click(On{W::Clear});
    for (int i = 0; i <= 10; i++) {
        Hand h = b.at(b.pad(0.2 + 0.05 * i, 0.5));
        h.pressure = 0.5f;
        i == 0 ? b.a.press(Button::Left, h) : b.a.follow(h);
        if (i == 10) b.a.release(Button::Left, h);
        b.tick();
    }
    b.rest();
    const uint64_t pen = print_of(b.s().pad);
    b.click(On{W::Pressure}, 0.3);
    b.rest();
    CHECK(print_of(b.s().pad) == pen);
}

TEST_CASE("the examples come back after the pad was cleared, in a size that fits the brush") {
    Bench b("ink");
    const uint64_t first = print_of(b.s().pad);
    b.click(On{W::Clear});
    b.rest();
    CHECK_FALSE(paints(b.s().pad));
    b.click(On{W::Examples});
    b.rest();
    CHECK(print_of(b.s().pad) == first);
    CHECK(b.s().pad.camera.zoom == 1);
    b.click(On{W::Size}, 0.98);
    b.click(On{W::Examples});
    b.rest();
    CHECK(b.s().pad.camera.zoom < 1);
    const auto all = b.s().pad.drawing.layer().sheet.bounds();
    REQUIRE(all);
    const Frame paper = b.s().paper();
    const paint::Camera& c = b.s().pad.camera;
    const paint::Point low = c.to_window(double(all->x0), double(all->y0)), top = c.to_window(double(all->x1), double(all->y1));
    CHECK(low.x >= 0);
    CHECK(low.y >= 0);
    CHECK(top.x <= paper.w);
    CHECK(top.y <= paper.h);
}

TEST_CASE("as long as a button is held, the strokes are those of the brush before it was changed") {
    Bench b("ink");
    b.click(On{W::Size}, 0.6);
    b.drag(b.pad(0.2, 0.5), b.pad(0.8, 0.5));
    b.rest();
    const uint64_t before = print_of(b.s().pad);
    const float size = b.s().brush().size;
    auto hold = [&] {
        b.wait(1000);
        b.press(b.on({W::Before}));
        b.rest();
        return print_of(b.s().pad);
    };
    auto let_go = [&] {
        b.release(b.on({W::Before}));
        CHECK(b.a.is_busy());
        b.tick();
        CHECK_FALSE(b.a.is_busy());  // what was there is back at once
        return print_of(b.s().pad);
    };
    CHECK(hold() == before);
    b.release(b.on({W::Before}));
    b.rest();
    CHECK(print_of(b.s().pad) == before);

    b.click(b.on_slider(b.find("hardness"), 0));
    b.rest();
    const uint64_t after = print_of(b.s().pad);
    REQUIRE(after != before);
    const Recipe now = b.recipe();
    CHECK(hold() == before);
    CHECK(b.recipe() == now);  // it only looks that way
    CHECK(b.s().brush().size == size);
    CHECK(let_go() == after);

    // The strokes that were painted since are there as well.
    b.drag(b.pad(0.5, 0.2), b.pad(0.5, 0.8));
    b.rest();
    const uint64_t more = print_of(b.s().pad);
    CHECK(more != after);
    const uint64_t both = hold();
    CHECK(both != before);
    CHECK(both != more);
    CHECK(let_go() == more);

    b.a.press(Button::Left, b.at(b.on({W::Before})));
    b.rest();
    b.a.lose_hand();
    b.rest();
    CHECK(print_of(b.s().pad) == more);
}

TEST_CASE("a stroke that is painted before the others show a change is one of them after that") {
    Bench b("ink");
    const paint::Point from = b.on_slider(b.find("hardness"), 1), to = b.on_slider(b.find("hardness"), 0);
    b.wait(1000);
    b.press(from);
    b.a.follow(b.at(to));
    b.release(to);
    b.press(b.pad(0.2, 0.5));  // at once
    b.move(b.pad(0.2, 0.5), b.pad(0.8, 0.5));
    b.release(b.pad(0.8, 0.5));
    b.rest();
    b.click(On{W::Undo});
    b.rest();
    const uint64_t back = print_of(b.s().pad);
    // All is painted once more, as two other brushes were there meanwhile.
    b.click(b.on_slider(b.find("fall_off"), 1));
    b.rest();
    b.click(b.on_slider(b.find("fall_off"), 0.5));
    b.rest();
    b.click(On{W::Undo});
    b.click(On{W::Undo});
    b.rest();
    CHECK_FALSE(b.s().is_changed());
    CHECK(print_of(b.s().pad) == back);
}

TEST_CASE("a brush that erases or blends gets something to work on, and one that paints does not") {
    Bench ink("ink"), eraser("eraser"), blend("blend");
    CHECK(ink.s().pad.drawing.layers().size() == 1);
    for (Bench* b : {&eraser, &blend}) {
        // Without the strokes there is only what they worked on.
        const uint64_t with = print_of(b->s().pad);
        b->click(On{W::Clear});
        b->rest();
        CHECK(paints(b->s().pad));
        CHECK(print_of(b->s().pad) != with);
    }
}

TEST_CASE("the paper can be dark, and is so from the start if the color is light") {
    Bench b("ink");
    CHECK_FALSE(b.s().dark);
    b.click(On{W::Paper});
    CHECK(b.s().dark);
    b.click(On{W::Cancel});
    b.a.choose(0xffee88);
    b.a.change_brush("ink");
    CHECK(b.s().dark);
}

TEST_CASE("the pad is looked at more closely with the wheel, and moved with the middle button or the space bar") {
    Bench b("ink");
    const paint::Point p = b.pad(0.5, 0.5);
    b.turn(p, 1);
    CHECK(b.s().pad.camera.zoom > 1);
    b.key('0', {.ctrl = true});
    CHECK(b.s().pad.camera.zoom == 1);
    const paint::Camera before = b.s().pad.camera;
    b.drag(p, {p.x + 50, p.y + 20}, Button::Middle);
    CHECK(b.s().pad.camera.x == doctest::Approx(before.x - 50));
    CHECK(b.s().pad.camera.y == doctest::Approx(before.y - 20));
    b.a.key(KEY_SPACE, {}, false);
    CHECK(b.a.cursor() == Cursor::Move);
    b.drag(p, {p.x - 50, p.y - 20});
    b.a.key_up(KEY_SPACE, {});
    CHECK(b.s().pad.camera.x == doctest::Approx(before.x));
    CHECK(b.a.cursor() == Cursor::Cross);
    CHECK(b.a.camera == paint::Camera{});
}

TEST_CASE("the ring shows the size of the brush where the hand would paint on the pad") {
    Bench b("marker");
    CHECK_FALSE(b.a.studio->ring());
    b.a.follow(b.at(b.pad(0.5, 0.5)));
    REQUIRE(b.s().ring());
    CHECK(b.s().ring()->r == doctest::Approx(double(b.s().brush().size) / 2).epsilon(0.05));
    b.a.follow(b.at(b.on({W::Done})));
    CHECK_FALSE(b.s().ring());
    b.a.follow(b.at(b.pad(0.5, 0.5)));
    b.a.leave_window();
    CHECK_FALSE(b.s().ring());
}

TEST_CASE("the size and the opacity of the pad stay within the limits of the brush") {
    Bench b("marker");
    b.click(On{W::Size}, 0.98);
    CHECK(b.s().brush().size == b.recipe().most_size);
    b.click(On{W::Size}, 0);
    CHECK(b.s().brush().size == b.recipe().least_size);
    b.turn(b.on({W::Size}), 3);
    CHECK(b.s().brush().size == b.recipe().least_size + 3);
    b.click(On{W::Opacity}, 0);
    CHECK(b.s().brush().opacity == 0.01f);
    b.click_twice({W::Opacity});
    CHECK(b.s().brush().opacity == b.recipe().opacity);
    b.click_twice({W::Size});
    CHECK(b.s().brush().size == b.recipe().size);
}

TEST_CASE("a hand that is lost in the middle of something leaves the studio usable") {
    Bench b("ink");
    const size_t n = b.find("fall_off");
    b.press(b.on_slider(n, 0.5));
    b.a.lose_hand();
    CHECK_FALSE(b.a.is_holding());
    b.a.follow(b.at(b.on_slider(n, 0.9)));
    CHECK(b.value("fall_off") == 0.5f);
    b.press(b.pad(0.3, 0.3));
    b.a.follow(b.at(b.pad(0.4, 0.4)));
    b.a.lose_hand();
    CHECK_FALSE(b.s().pad.drawing.is_drawing());
    b.click(b.on_slider(n, 1));
    CHECK(b.value("fall_off") == 1);
}

TEST_CASE("a button counts only if it is let go where it was pressed") {
    Bench b("ink");
    b.press(b.on({W::Done}));
    b.release(b.pad(0.5, 0.5));
    CHECK(b.a.studio);
    b.press(b.pad(0.5, 0.5));
    b.release(b.on({W::Done}));
    CHECK(b.a.studio);
}

// The window

TEST_CASE("everything is within the window and beside each other, however small that is") {
    using P = Studio::Panel;
    for (const auto& [w, h] : {std::pair{480.0, 320.0}, {640.0, 480.0}, {900.0, 600.0}, {1280.0, 800.0}, {1920.0, 1080.0}, {3840.0, 2160.0}}) {
        INFO(w << " by " << h);
        Bench b("ink");
        b.open(Section::Second);
        b.click(On{W::AddSecond});
        b.click(On{W::Other, 1});
        b.a.resize(w, h, 1);
        b.rest();
        const P panels[] = {P::Bar, P::Sections, P::Settings, P::Words, P::Foot};
        double covered = b.s().paper().w * b.s().paper().h;
        for (const P p : panels) {
            const Frame f = b.s().frame(p);
            CHECK(f.x >= 0);
            CHECK(f.y >= 0);
            CHECK(f.x + f.w <= w);
            CHECK(f.y + f.h <= h);
            covered += f.w * f.h;
            if (p == P::Settings) continue;
            const auto parts = b.s().parts(p);
            for (size_t i = 0; i < parts.size(); i++) {
                const Frame& q = parts[i].at;
                CHECK(q.x >= 0);
                CHECK(q.x + q.w <= f.w);
                CHECK(q.y + q.h <= f.h + 1);
                for (size_t k = 0; k < i; k++) {
                    const Frame& o = parts[k].at;
                    const bool apart = q.x + q.w <= o.x + 0.001 || o.x + o.w <= q.x + 0.001 || q.y + q.h <= o.y + 0.001 || o.y + o.h <= q.y + 0.001;
                    CHECK(apart);
                }
            }
        }
        CHECK(covered == doctest::Approx(w * h));
        for (int i = 0; i < paint::SECTIONS; i++) {
            b.open(Section(i));
            CHECK(b.s().section == Section(i));
            for (const Studio::Part& part : b.s().parts(P::Settings)) {
                CHECK(part.at.x >= 0);
                CHECK(part.at.x + part.at.w <= b.s().frame(P::Settings).w);
            }
        }
        CHECK(b.s().where({W::Done}));
        CHECK(b.s().where({W::Cancel}));
    }
}

TEST_CASE("the size of the window and its scale can change while the studio is open") {
    Bench b("ink");
    b.drag(b.pad(0.2, 0.5), b.pad(0.8, 0.5));
    const paint::Point mid = b.s().pad.camera.to_canvas(b.s().paper().w / 2, b.s().paper().h / 2);
    b.a.resize(1800, 1200, 2);
    CHECK(b.s().w == 900);
    const paint::Point now = b.s().pad.camera.to_canvas(b.s().paper().w / 2, b.s().paper().h / 2);
    CHECK(now.x == doctest::Approx(mid.x));
    CHECK(now.y == doctest::Approx(mid.y));
    b.click(b.on_slider(b.find("fall_off"), 1));
    CHECK(b.value("fall_off") == 1);
}

TEST_CASE("the studio comes to rest, and then needs no more pictures") {
    Bench b("pencil");
    CHECK_FALSE(b.a.is_busy());
    b.click(b.on_slider(b.find("hardness"), 1));
    CHECK(b.a.is_busy());
    b.rest();
    b.open(Section::Shape);
    b.click(On{W::Picture, 0});
    b.rest();
    CHECK_FALSE(b.a.is_busy());
}
