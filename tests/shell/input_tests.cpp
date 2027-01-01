// What SDL tells about the mouse, the pen, fingers and keys, and what the app makes of it. No window is needed for that.
#include <cmath>

#include "app/acting.hpp"
#include "app/input.hpp"

using namespace app;
using paint::Point;
using paint::Tool;

namespace {

uint64_t at(uint64_t ms) { return 1'000'000'000 + ms * 1'000'000; }

struct Tester {
    App a = small();
    Input i{1, 1};

    void mouse_moves(uint64_t ms, double x, double y, SDL_MouseID which = 0) {
        SDL_Event e = blank_event();
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.timestamp = at(ms);
        e.motion.which = which;
        e.motion.x = float(x);
        e.motion.y = float(y);
        i.pass(a, e);
    }
    void button(bool down, uint64_t ms, double x, double y, SDL_MouseID which = 0) {
        SDL_Event e = blank_event();
        e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.timestamp = at(ms);
        e.button.which = which;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = float(x);
        e.button.y = float(y);
        i.pass(a, e);
    }
    void plain_event(SDL_EventType type) {
        SDL_Event e = blank_event();
        e.type = type;
        i.pass(a, e);
    }
    void pen_moves_to(uint64_t ms, double x, double y, SDL_PenInputFlags held = 0) {
        SDL_Event e = blank_event();
        e.type = SDL_EVENT_PEN_MOTION;
        e.pmotion.timestamp = at(ms);
        e.pmotion.pen_state = held;
        e.pmotion.x = float(x);
        e.pmotion.y = float(y);
        i.pass(a, e);
    }
    void pen_touches(bool down, uint64_t ms, double x, double y, SDL_PenInputFlags held = 0, SDL_PenID which = 0) {
        SDL_Event e = blank_event();
        e.type = down ? SDL_EVENT_PEN_DOWN : SDL_EVENT_PEN_UP;
        e.ptouch.timestamp = at(ms);
        e.ptouch.which = which;
        e.ptouch.pen_state = held;
        e.ptouch.x = float(x);
        e.ptouch.y = float(y);
        i.pass(a, e);
    }
    void pen_switch(bool down, Uint8 n, uint64_t ms, double x, double y, SDL_PenInputFlags held = 0) {
        SDL_Event e = blank_event();
        e.type = down ? SDL_EVENT_PEN_BUTTON_DOWN : SDL_EVENT_PEN_BUTTON_UP;
        e.pbutton.timestamp = at(ms);
        e.pbutton.button = n;
        e.pbutton.pen_state = held;
        e.pbutton.x = float(x);
        e.pbutton.y = float(y);
        i.pass(a, e);
    }
    void pen_axis(SDL_PenAxis axis, float value, uint64_t ms = 0, double x = 0, double y = 0, SDL_PenInputFlags held = 0, SDL_PenID which = 0) {
        SDL_Event e = blank_event();
        e.type = SDL_EVENT_PEN_AXIS;
        e.paxis.timestamp = at(ms);
        e.paxis.which = which;
        e.paxis.pen_state = held;
        e.paxis.x = float(x);
        e.paxis.y = float(y);
        e.paxis.axis = axis;
        e.paxis.value = value;
        i.pass(a, e);
    }
    void pen_nears(bool in, SDL_PenID which = 0) {
        SDL_Event e = blank_event();
        e.type = in ? SDL_EVENT_PEN_PROXIMITY_IN : SDL_EVENT_PEN_PROXIMITY_OUT;
        e.pproximity.which = which;
        i.pass(a, e);
    }
    void key_down(SDL_Keycode code, SDL_Keymod mod) {
        SDL_Event e = blank_event();
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.key = code;
        e.key.mod = mod;
        i.pass(a, e);
    }

    // Tells the app how a pen is tilted.
    void tilt_pen(SDL_PenID which, float x, float y) {
        pen_axis(SDL_PEN_AXIS_XTILT, x, 0, 0, 0, 0, which);
        pen_axis(SDL_PEN_AXIS_YTILT, y, 0, 0, 0, 0, which);
    }
    // Draws a line with the pen from x0 to x0 + 200, the way SDL tells it.
    void pen_line(double x0, double y, float press, SDL_PenInputFlags tip = 0) {
        pen_moves_to(0, x0, y, tip);
        pen_touches(true, 0, x0, y, tip);
        for (uint64_t k = 0; k <= 20; k++) {
            pen_moves_to(k * 5, x0 + double(k) * 10, y, tip);
            pen_axis(SDL_PEN_AXIS_PRESSURE, press, k * 5, x0 + double(k) * 10, y, tip);
        }
        pen_touches(false, 101, x0 + 200, y, tip);
    }
    // The pen goes from one place to another in steps of 5 ms, with some of its switches held.
    void pen_goes(double x0, double y0, double x1, double y1, SDL_PenInputFlags held) {
        for (uint64_t k = 0; k <= 20; k++) {
            const double t = double(k) / 20;
            pen_moves_to(k * 5, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, held);
        }
    }
    // A finger goes down at one place and up at another.
    void finger_goes(double x0, double y0, double x1, double y1) {
        button(true, 0, x0, y0, SDL_TOUCH_MOUSEID);
        mouse_moves(10, x1, y1, SDL_TOUCH_MOUSEID);
        button(false, 20, x1, y1, SDL_TOUCH_MOUSEID);
    }

    int width_at(int64_t x, int64_t y) const {
        int n = 0;
        for (int64_t dy = -60; dy < 60; dy++) n += alpha_at(a, x, y + dy) >= 128;
        return n;
    }
    // How many rows a line along y = 300 takes up. The grain of the paper leaves holes in it.
    int rows() const {
        int n = 0;
        for (int64_t y = 200; y < 400; y++) {
            bool some = false;
            for (int64_t x = 380; x < 420; x++) some |= a.drawing.layer().sheet.pixel(x, y) != 0;
            n += some;
        }
        return n;
    }
};

}  // namespace

TEST_CASE("the pen's pressure sets the width of ink") {
    Tester t;
    set(t.a, Tool::Ink).size = 40;
    t.pen_line(300, 200, 0.2f);
    t.pen_line(300, 400, 1);
    const int light = t.width_at(400, 200), hard = t.width_at(400, 400);
    CHECK(light > 5);
    CHECK(light < 18);
    CHECK(hard >= 38);
}

TEST_CASE("the other end of the pen rubs out, whatever the tool is") {
    Tester t;
    t.pen_line(300, 300, 1);
    CHECK(alpha_at(t.a, 400, 300) == 255);
    t.pen_line(300, 300, 1, SDL_PEN_INPUT_ERASER_TIP);
    CHECK(alpha_at(t.a, 400, 300) == 0);
    CHECK(t.a.brush().make == paint::basic(Tool::Ink));
}

// The ring goes where the edge of a hard brush is half as strong, which is just inside its size.
bool ring_is(const App& a, double x, double radius) {
    const auto r = a.ring();
    return r && r->at == paint::Point{x, 300} && std::abs(r->r - radius) < 0.3;
}

TEST_CASE("the ring around the pen shows which end of it is down") {
    Tester t;
    set(t.a, Tool::Ink).size = 20;
    set(t.a, Tool::Eraser).size = 60;
    t.pen_moves_to(0, 300, 300);
    CHECK(ring_is(t.a, 300, 10));
    t.pen_moves_to(8, 300, 300, SDL_PEN_INPUT_ERASER_TIP);
    CHECK(ring_is(t.a, 300, 30));
    t.pen_nears(false);
    CHECK(!t.a.ring());
}

TEST_CASE("the lower switch of the pen moves the canvas, with or without the tip down") {
    Tester t;
    t.pen_switch(true, 1, 0, 300, 300, SDL_PEN_INPUT_BUTTON_1);
    t.pen_goes(300, 300, 400, 350, SDL_PEN_INPUT_BUTTON_1);
    t.pen_switch(false, 1, 110, 400, 350);
    CHECK(t.a.camera.to_window(0, 0) == Point{100, 50});
    // It is let go, so the pen only hovers now.
    t.pen_goes(400, 350, 300, 300, 0);
    CHECK(t.a.camera.to_window(0, 0) == Point{100, 50});
    // The switch was held already when the tip came down.
    t.pen_touches(true, 200, 300, 300, SDL_PEN_INPUT_BUTTON_1 | SDL_PEN_INPUT_DOWN);
    t.pen_goes(300, 300, 200, 250, SDL_PEN_INPUT_BUTTON_1 | SDL_PEN_INPUT_DOWN);
    t.pen_touches(false, 310, 200, 250, SDL_PEN_INPUT_BUTTON_1);
    CHECK(t.a.camera.to_window(0, 0) == Point{0, 0});
    CHECK(is_clean(t.a));
}

TEST_CASE("the upper switch of the pen takes up a color, and the third one rubs out") {
    Tester t;
    t.a.choose(0xb01020);
    t.pen_line(300, 300, 1);
    t.a.choose(0x000000);
    t.pen_switch(true, 2, 200, 400, 300, SDL_PEN_INPUT_BUTTON_2);
    t.pen_switch(false, 2, 210, 400, 300);
    const uint32_t rgb = t.a.color.rgb();
    CHECK((rgb >> 16 & 255) > 0xa8);
    CHECK((rgb & 255) < 0x28);
    CHECK(paints_at(t.a, 400, 300));
    t.pen_line(300, 300, 1, SDL_PEN_INPUT_BUTTON_3);
    CHECK(!paints_at(t.a, 400, 300));
    CHECK(t.a.brush().make == paint::basic(Tool::Ink));
}

TEST_CASE("a switch that is pressed while the pen paints does not end the line") {
    Tester t;
    t.pen_touches(true, 0, 200, 300);
    t.pen_axis(SDL_PEN_AXIS_PRESSURE, 1, 0, 200, 300);
    t.pen_goes(200, 300, 300, 300, SDL_PEN_INPUT_DOWN);
    t.pen_switch(true, 1, 105, 300, 300, SDL_PEN_INPUT_BUTTON_1 | SDL_PEN_INPUT_DOWN);
    t.pen_switch(false, 1, 106, 300, 300, SDL_PEN_INPUT_DOWN);
    t.pen_goes(300, 300, 400, 300, SDL_PEN_INPUT_DOWN);
    t.pen_touches(false, 220, 400, 300);
    CHECK(paints_at(t.a, 250, 300));
    CHECK(paints_at(t.a, 350, 300));
    CHECK(t.a.camera.to_window(0, 0) == Point{0, 0});
}

TEST_CASE("a tablet that is unplugged ends the line, and the mouse does not go on with it") {
    Tester t;
    t.pen_touches(true, 0, 200, 300, 0, 5);
    t.pen_axis(SDL_PEN_AXIS_PRESSURE, 1, 0, 200, 300, 0, 5);
    t.pen_goes(200, 300, 300, 300, SDL_PEN_INPUT_DOWN);
    // The other end of the pen has gone long ago, and is only told of now.
    t.pen_nears(false, 4);
    CHECK(t.a.is_busy());
    t.pen_nears(false, 5);
    CHECK(!t.a.is_busy());
    CHECK(!t.a.ring());
    t.mouse_moves(200, 300, 600);
    CHECK(paints_at(t.a, 250, 300));
    CHECK(!paints_at(t.a, 300, 450));
}

TEST_CASE("a pen that cannot tell its pressure presses fully") {
    Tester t;
    set(t.a, Tool::Ink) = {basic(Tool::Ink), 20, 1, 0};
    t.pen_touches(true, 0, 200, 300);
    t.pen_goes(200, 300, 400, 300, SDL_PEN_INPUT_DOWN);
    t.pen_touches(false, 110, 400, 300);
    CHECK(std::abs(t.width_at(350, 300) - 20) <= 1);
    // From then on that is known from the beginning.
    t.pen_touches(true, 1000, 500, 300);
    t.pen_touches(false, 1010, 500, 300);
    CHECK(std::abs(t.width_at(500, 300) - 20) <= 1);
}

TEST_CASE("the first touch of a pen leaves no blot before it tells its pressure") {
    Tester t;
    set(t.a, Tool::Ink) = {basic(Tool::Ink), 40, 1, 0};
    t.pen_line(200, 300, 0.2f);
    for (int64_t x = 180; x < 420; x++) CHECK(t.width_at(x, 300) <= 10);
}

TEST_CASE("the mouse does not get in the way of the pen") {
    Tester t;
    t.pen_touches(true, 0, 200, 300);
    t.mouse_moves(5, 200, 700);
    t.button(true, 6, 200, 700);
    t.button(false, 7, 200, 700);
    t.plain_event(SDL_EVENT_WINDOW_MOUSE_LEAVE);
    t.pen_goes(200, 300, 400, 300, SDL_PEN_INPUT_DOWN);
    CHECK(t.a.is_busy());
    t.pen_touches(false, 110, 400, 300);
    CHECK(!t.a.is_busy());
    CHECK(paints_at(t.a, 300, 300));
    CHECK(!paints_at(t.a, 200, 500));
}

TEST_CASE("fingers paint until there is a pen, and then move the canvas") {
    Tester before;
    before.finger_goes(200, 300, 400, 300);
    CHECK(!is_clean(before.a));
    Tester t;
    t.pen_nears(true);
    t.finger_goes(200, 300, 260, 340);
    CHECK(is_clean(t.a));
    CHECK(t.a.camera.to_window(0, 0) == Point{60, 40});
    // They still work on the panels.
    const auto [x, y] = middle_of(t.a, Panel::Brushes, {What::Row, 2});
    t.finger_goes(x, y, x, y);
    CHECK(t.a.brush().make == paint::basic(Tool::Marker));
}

TEST_CASE("a palm on the screen does not keep the pen from painting") {
    Tester t;
    t.pen_nears(true);
    t.button(true, 0, 500, 600, SDL_TOUCH_MOUSEID);
    t.pen_line(300, 300, 1);
    t.button(false, 200, 510, 610, SDL_TOUCH_MOUSEID);
    CHECK(paints_at(t.a, 400, 300));
    CHECK(!paints_at(t.a, 450, 450));
    CHECK(t.a.camera.to_window(0, 0) == Point{0, 0});
}

TEST_CASE("a pen that lies on the tablet does not disturb the mouse") {
    Tester t;
    t.button(true, 0, 200, 300);
    t.mouse_moves(10, 300, 300);
    t.pen_moves_to(12, 300, 700);
    t.mouse_moves(20, 400, 300);
    t.button(false, 30, 400, 300);
    CHECK(paints_at(t.a, 350, 300));
    CHECK(!paints_at(t.a, 300, 500));
}

TEST_CASE("places are told in units of the window, which has more pixels than that") {
    Tester t{App(1600, 1000, 1.25), Input(1.25)};
    t.button(true, 0, 200, 200);
    t.button(false, 20, 200, 200);
    CHECK(alpha_at(t.a, 250, 250) == 255);
}

TEST_CASE("keys come through with what is held along with them") {
    Tester t;
    click(t.a, 300, 300);
    t.key_down('z', SDL_KMOD_LCTRL);
    CHECK(is_clean(t.a));
    t.key_down('z', SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT);
    CHECK(!is_clean(t.a));
    // The right ones and other locks count for the same.
    t.key_down('z', SDL_KMOD_RCTRL | SDL_KMOD_NUM);
    CHECK(is_clean(t.a));
    t.plain_event(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
    CHECK(t.a.wish == Wish::Quit);
    t.a.wish = Wish::Nothing;
    click(t.a, 300, 300);
    t.plain_event(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
    CHECK(t.a.wish == Wish::Nothing);
    CHECK((t.a.question == Question{false, Next::Quit}));
}

TEST_CASE("enter on the number pad does what the other one does") {
    Tester t;
    click(t.a, 300, 300);
    t.plain_event(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
    REQUIRE(t.a.question);
    t.key_down(SDLK_KP_ENTER, SDL_KMOD_NUM);
    CHECK(!t.a.question);
    CHECK(t.a.wish == Wish::Save);
}

TEST_CASE("without Num Lock the number pad moves in what is typed") {
    Tester t;
    t.a.open_library();
    click_on(t.a, Panel::Library, {What::Search});
    t.a.write("nd");
    auto types_after = [&](SDL_Keycode key, const char* text) {
        t.key_down(key, 0);
        t.a.write(text);
        return t.a.browse.search.text;
    };
    CHECK(types_after(SDLK_KP_7, "a") == "and");
    CHECK(types_after(SDLK_KP_1, "y") == "andy");
    CHECK(types_after(SDLK_KP_4, "r") == "andry");
    CHECK(types_after(SDLK_KP_6, "!") == "andry!");
    t.key_down(SDLK_KP_7, 0);
    CHECK(types_after(SDLK_KP_PERIOD, "l") == "lndry!");
    // With it they write digits, which come by themselves.
    t.key_down(SDLK_KP_7, SDL_KMOD_NUM);
    t.a.write("7");
    CHECK(t.a.browse.search.text == "l7ndry!");
}

TEST_CASE("brackets with alt or shift come through") {
    Tester t;
    paint::Brush& ink = set(t.a, Tool::Ink);
    ink.hard = 0.5f;
    ink.smooth = 0.5f;
    t.key_down('[', SDL_KMOD_LALT);
    CHECK(ink.smooth == 0.45f);
    t.key_down(']', SDL_KMOD_RALT);
    CHECK(ink.smooth == 0.5f);
    t.key_down('[', SDL_KMOD_LSHIFT);
    CHECK(ink.hard == 0.25f);
    t.key_down('}', SDL_KMOD_RSHIFT);
    CHECK(ink.hard == 0.5f);
    CHECK(ink.size == paint::FRESH[0].size);
}

TEST_CASE("shift and the tip of the pen draw a line that has the pressure of the pen all along") {
    Tester t;
    set(t.a, Tool::Ink).size = 40;
    t.pen_line(100, 300, 1);
    t.key_down(SDLK_LSHIFT, SDL_KMOD_LSHIFT);
    // The pen tells how hard it presses only after it has touched.
    t.pen_moves_to(200, 700, 300);
    t.pen_touches(true, 200, 700, 300);
    t.pen_axis(SDL_PEN_AXIS_PRESSURE, 0.2f, 205, 700, 300);
    t.pen_touches(false, 300, 700, 300);
    for (int64_t x : {400, 500, 650}) {
        CHECK(t.width_at(x, 300) > 5);
        CHECK(t.width_at(x, 300) < 18);
    }
}

TEST_CASE("a straight line has the hardest press of the tap that draws it") {
    // However slowly it is pressed: from 5 to 30 ms between two reports.
    for (bool held : {false, true}) for (uint64_t step : {5, 15, 30}) {
        CAPTURE(held);
        CAPTURE(step);
        Tester t;
        set(t.a, Tool::Ink) = {basic(Tool::Ink), 30, 1, 0.1f};
        t.pen_line(100, 300, 1);
        t.key_down(SDLK_LSHIFT, SDL_KMOD_LSHIFT);
        t.pen_moves_to(1000, 700, 300);
        t.pen_touches(true, 1000, 700, 300);
        for (uint64_t k = 1; k <= 8; k++) {
            t.pen_axis(SDL_PEN_AXIS_PRESSURE, 0.08f * float(k), 1000 + k * step, 700, 300);
            t.a.tick(at(1000 + k * step));
        }
        const uint64_t pressed = 1000 + 8 * step;
        CHECK(t.a.is_busy());
        CHECK(t.width_at(500, 300) == 0);
        // It comes by itself, or when the pen leaves.
        if (held) t.a.tick(at(pressed + 60));
        else t.pen_touches(false, pressed + 5, 700, 300);
        t.a.tick(at(pressed + 70));
        for (int64_t x : {350, 500, 650, 695}) CHECK(std::abs(t.width_at(x, 300) - 19) <= 1);
    }
}

TEST_CASE("a straight line does not wait for a hand that is not quite even") {
    Tester t;
    set(t.a, Tool::Ink) = {basic(Tool::Ink), 30, 1, 0.1f};
    t.pen_line(100, 300, 1);
    t.key_down(SDLK_LSHIFT, SDL_KMOD_LSHIFT);
    t.pen_moves_to(1000, 700, 300);
    t.pen_touches(true, 1000, 700, 300);
    t.pen_axis(SDL_PEN_AXIS_PRESSURE, 0.8f, 1005, 700, 300);
    for (uint64_t k = 1; k <= 14; k++) {
        t.pen_axis(SDL_PEN_AXIS_PRESSURE, 0.8f + 0.0005f * float(k), 1005 + k * 5, 700, 300);
        t.a.tick(at(1005 + k * 5));
    }
    CHECK(std::abs(t.width_at(500, 300) - 24) <= 1);
}

TEST_CASE("the line leaves the first touch of the pen as wide as that") {
    for (float smooth : {0.0f, 0.1f, 0.5f}) for (bool rests : {false, true}) {
        CAPTURE(smooth);
        CAPTURE(rests);
        Tester t;
        set(t.a, Tool::Ink) = {basic(Tool::Ink), 30, 1, smooth};
        t.pen_touches(true, 0, 200, 300);
        t.pen_axis(SDL_PEN_AXIS_PRESSURE, 0.6f, 0, 200, 300, SDL_PEN_INPUT_DOWN);
        for (uint64_t k = 1; k <= 60; k++) t.pen_moves_to(k * 8 + (rests ? 300 : 0), 200 + double(k) * 4, 300, SDL_PEN_INPUT_DOWN);
        t.pen_touches(false, 900, 440, 300);
        for (int64_t x = 200; x < 440; x++) CHECK(std::abs(t.width_at(x, 300) - 18) <= 1);
    }
}

TEST_CASE("what one pen cannot tell, another one may") {
    Tester t;
    set(t.a, Tool::Ink) = {basic(Tool::Ink), 20, 1, 0};
    t.pen_line(200, 300, 0.5f);
    t.pen_touches(true, 1000, 200, 500, SDL_PEN_INPUT_DOWN, 7);
    t.pen_touches(false, 1010, 200, 500, 0, 7);
    CHECK(std::abs(t.width_at(200, 500) - 20) <= 1);
}

TEST_CASE("the eraser rubs freely, whatever was drawn before") {
    Tester t;
    click_on(t.a, Panel::Brushes, Spot::draws(Draws::Ellipse));
    t.pen_line(300, 300, 1, SDL_PEN_INPUT_ERASER_TIP);
    CHECK(!t.a.drawing.has_shape());
    CHECK(t.a.draws == Draws::Ellipse);
    plain(t.a, 'e');
    CHECK(t.a.draws == Draws::Free);
    plain(t.a, 'e');
    CHECK(t.a.brush().make == paint::basic(Tool::Ink));
    CHECK(t.a.draws == Draws::Free);
}

TEST_CASE("a tilted pencil shades with its side, and no other brush minds") {
    // The sixth one has no width of its own to see.
    for (Tool tool : {Tool::Ink, Tool::Pencil, Tool::Marker, Tool::Air, Tool::Eraser}) {
        std::vector<int> widths;
        for (float tilt : {0.0f, 25.0f, 45.0f, 62.0f}) {
            Tester t;
            set(t.a, tool).size = 12;
            set(t.a, tool).opacity = 1;
            if (tool == Tool::Eraser) {
                take(t.a, Tool::Marker);
                drag(t.a, 200, 300, 600, 300);
            }
            take(t.a, tool);
            t.tilt_pen(0, tilt, 0);
            t.pen_line(300, 300, 1);
            widths.push_back(t.rows());
        }
        CHECK(widths[0] == widths[1]);
        if (tool == Tool::Pencil) {
            CHECK(widths[2] > widths[0] * 2);
            CHECK(widths[3] > widths[0] * 5);
            CHECK(widths[3] < widths[0] * 8);
        } else {
            CHECK(widths[2] == widths[0]);
            CHECK(widths[3] == widths[0]);
        }
    }
}

TEST_CASE("the tilt is one angle, however the pen leans, and each pen has its own") {
    Tester t;
    CHECK(t.i.tilt(5) == 0);
    t.tilt_pen(5, -40, 0);
    CHECK(std::abs(t.i.tilt(5) - 40) < 0.01f);
    CHECK(t.i.tilt(6) == 0);
    t.tilt_pen(6, 0, 55);
    CHECK(std::abs(t.i.tilt(6) - 55) < 0.01f);
    CHECK(std::abs(t.i.tilt(5) - 40) < 0.01f);
    // It leans both ways by 40, which is farther than 40.
    t.tilt_pen(5, 40, -40);
    CHECK(t.i.tilt(5) > 49);
    CHECK(t.i.tilt(5) < 51);
    // SDL does not tell the tilt again when a pen that went away comes back as it was.
    t.pen_nears(false, 5);
    CHECK(t.i.tilt(5) > 49);
    // On X11 it is a part of 64 degrees. Whatever is flatter than flat is a fault.
    Tester x{small(), Input(1, 64)};
    x.tilt_pen(5, 0.5f, 0);
    CHECK(std::abs(x.i.tilt(5) - 32) < 0.01f);
    t.tilt_pen(5, 200, 0);
    CHECK(std::abs(t.i.tilt(5) - 89) < 0.1f);
}

TEST_CASE("the ring shows how wide the side of the pencil is, and a mouse has none") {
    Tester t;
    take(t.a, Tool::Pencil);
    set(t.a, Tool::Pencil).size = 10;
    set(t.a, Tool::Pencil).hard = 1;
    t.tilt_pen(0, 70, 0);
    t.pen_moves_to(0, 300, 300);
    CHECK(ring_is(t.a, 300, 35));
    set(t.a, Tool::Pencil).size = 400;
    CHECK(ring_is(t.a, 300, 250));
    set(t.a, Tool::Pencil).size = 10;
    t.mouse_moves(0, 310, 300);
    CHECK(ring_is(t.a, 310, 5));
}

TEST_CASE("a line drawn with the side of the pencil keeps that when S makes it perfect") {
    Tester t;
    take(t.a, Tool::Pencil);
    set(t.a, Tool::Pencil).size = 12;
    t.tilt_pen(0, 65, 0);
    t.pen_line(300, 300, 0.8f);
    plain(t.a, 's');
    t.a.tick(3'000'000'000);
    CHECK(t.a.drawing.has_shape());
    CHECK(t.rows() > 55);
}

TEST_CASE("a tip can point where the pen leans, or turn as the pen is twisted, however the canvas is turned") {
    // How many pixels a dot of a very flat tip takes up across and down on the screen.
    auto dot = [](paint::Turner by, float right, float near, float degrees, double turn, bool flipped) {
        Tester t;
        paint::Recipe r;
        r.size = 60, r.roundness = 0.1f, r.turned_by = by;
        t.a.take(t.a.library.add(r, ""));
        if (flipped) t.a.camera.flip(400, 300);
        t.a.camera.turn_to(400, 300, turn);
        t.tilt_pen(0, right, near);
        t.pen_axis(SDL_PEN_AXIS_ROTATION, degrees);
        t.pen_moves_to(0, 400, 300);
        t.pen_touches(true, 0, 400, 300);
        t.pen_axis(SDL_PEN_AXIS_PRESSURE, 1, 1, 400, 300);
        t.pen_touches(false, 10, 400, 300);
        std::pair<int, int> seen{0, 0};
        for (int i = -40; i < 40; i++) {
            auto is_on = [&](double x, double y) {
                const Point p = t.a.camera.to_canvas(x + 0.5, y + 0.5);
                return alpha_at(t.a, int64_t(std::floor(p.x)), int64_t(std::floor(p.y))) >= 128;
            };
            seen.first += is_on(400 + i, 300), seen.second += is_on(400, 300 + i);
        }
        return seen;
    };
    for (double turn : {0.0, 0.7}) for (bool flipped : {false, true}) {
        CAPTURE(turn);
        CAPTURE(flipped);
        const auto right = dot(paint::Turner::Lean, 50, 0, 0, turn, flipped), near = dot(paint::Turner::Lean, 0, 50, 0, turn, flipped);
        CHECK(right.first > 50);
        CHECK(right.second < 10);
        CHECK(near.first < 10);
        CHECK(near.second > 50);
        const auto twisted = dot(paint::Turner::Twist, 0, 0, 90, turn, flipped), not_twisted = dot(paint::Turner::Twist, 0, 0, 0, turn, flipped);
        CHECK(twisted.second > 50);
        CHECK(not_twisted.first > 50);
    }
}

TEST_CASE("what was read all at once is spread over the time since SDL was asked before") {
    using Times = std::vector<uint64_t>;
    // X11: a few hundred nanoseconds from one to the next, while a picture took 40 ms.
    CHECK((spread({at(140), at(140) + 300, at(140) + 900, at(140) + 1400}, at(100), at(140)) == Times{at(110), at(120), at(130), at(140)}));
    CHECK((spread({at(140) + 300}, at(100), at(140)) == Times{at(140)}));
    CHECK(spread({}, at(100), at(140)).empty());
    // Wayland tells when each of them happened, and what was read earlier has its time already.
    CHECK((spread({at(95), at(101), at(107), at(139)}, at(100), at(140)) == Times{at(95), at(101), at(107), at(139)}));
    CHECK((spread({at(95), at(98), at(140), at(140) + 300}, at(100), at(140)) == Times{at(95), at(98), at(120), at(140)}));
    // One that does not tell lies between those that do.
    CHECK((spread({at(110), at(140) + 300, at(130)}, at(100), at(140)) == Times{at(110), at(120), at(130)}));
}

TEST_CASE("a quick stroke gets as far when its moves are only read after each slow picture") {
    // The hand goes to and fro, with a brush that steadies it. Every 200 ms the app has time to look.
    enum { Told, Read, Spread };
    auto farthest = [](int how) {
        Tester t;
        set(t.a, Tool::Ink).smooth = 0.4f;
        t.button(true, 0, 200, 300);
        for (uint64_t from = 0; from < 1200; from += 200) {
            std::vector<uint64_t> times;
            for (uint64_t ms = from + 5; ms <= from + 200; ms += 5) times.push_back(how == Told ? at(ms) : at(from + 200) + ms);
            if (how == Spread) times = spread(times, at(from), at(from + 200));
            for (size_t i = 0; i < times.size(); i++) {
                const double way = 3 * double(from + 5 * (i + 1)), x = std::abs(std::fmod(way, 1200.0) - 600);
                t.a.follow({.x = 800 - x, .y = 300 + 0.05 * way, .at_ns = times[i]});
            }
            t.a.tick(at(from + 200));
        }
        return t.a.drawing.layer().sheet.bounds().value_or(paint::Area{}).x1;
    };
    CHECK(farthest(Told) - farthest(Read) > 20);
    CHECK(std::abs(farthest(Told) - farthest(Spread)) <= 1);
}
