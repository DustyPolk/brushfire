// Which place of the canvas is where in the window.
#include "doctest.h"
#include "paint/camera.hpp"

using namespace paint;

static bool near(double a, double b, double by = 0.000001) { return std::abs(a - b) < by; }

TEST_CASE("zooming keeps the place under the pointer") {
    Camera c{.x = -300, .y = 40, .zoom = 0.8};
    Point p = c.to_canvas(700, 300);
    for (double zoom : {0.06, 0.33, 1.0, 7.5, 32.0}) {
        c.zoom_to(700, 300, zoom);
        Point n = c.to_canvas(700, 300);
        CHECK(c.zoom == zoom);
        CHECK(near(n.x, p.x));
        CHECK(near(n.y, p.y));
    }
    c.zoom_to(0, 0, 1000);
    CHECK(c.zoom == MAX_ZOOM);
    c.zoom_to(0, 0, 0);
    CHECK(c.zoom == MIN_ZOOM);
}

TEST_CASE("panning moves the canvas with the hand") {
    Camera c{.zoom = 2};
    c.pan(30, -10);
    CHECK(c.to_canvas(30, -10) == Point{0, 0});
}

TEST_CASE("each zoom shows the smallest copy that is sharp") {
    struct Want { double zoom; int level; };
    for (Want w : {Want{32, 0}, {1, 0}, {0.51, 0}, {0.5, 1}, {0.26, 1}, {0.25, 2}, {0.05, 4}, {0.02, 5}})
        CHECK(Camera{.zoom = w.zoom}.level() == w.level);
}

TEST_CASE("fitting shows the whole drawing in the middle") {
    Camera c = Camera::fit_of({1000, 1000, 5000, 2000}, 1000, 800);
    CHECK(near(c.zoom, 0.225, 0.0001));
    Point p = c.to_canvas(500, 400);
    CHECK(near(p.x, 3000, 0.001));
    CHECK(near(p.y, 1500, 0.001));
    // Something small is not blown up.
    CHECK(Camera::fit_of({0, 0, 10, 10}, 1000, 800).zoom == 1);
}

TEST_CASE("a turned or mirrored view leads to the same place and back, and its middle stays put") {
    for (bool flipped : {false, true})
        for (double turn : {0.0, 0.3, 1.5707963267948966, -2.9})
            for (double zoom : {0.07, 1.0, 5.0}) {
                Camera c{-300, 40, zoom, turn, flipped};
                Point p = c.to_canvas(700, 300);
                Point w = c.to_window(p.x, p.y);
                CHECK(near(w.x, 700));
                CHECK(near(w.y, 300));
                // Whatever is done to the view, this place stays under the pointer.
                c.zoom_to(700, 300, 1.5);
                c.turn_to(700, 300, turn + 4);
                c.flip(700, 300);
                c.turn_on(700, 300, 1);
                Point n = c.to_canvas(700, 300);
                CHECK(near(n.x, p.x, 0.00001));
                CHECK(near(n.y, p.y, 0.00001));
                // And the canvas goes along with the hand.
                Point a = c.to_canvas(10, 20);
                c.pan(30, -15);
                Point b = c.to_canvas(40, 5);
                CHECK(near(b.x, a.x, 0.00001));
                CHECK(near(b.y, a.y, 0.00001));
            }
}

TEST_CASE("a mirror swaps left and right on the screen, however the canvas is turned") {
    Camera c{.x = 20, .y = -70, .zoom = 2, .turn = 0.7};
    Point p = c.to_canvas(430, 260);
    c.flip(400, 300);
    Point w = c.to_window(p.x, p.y);
    CHECK(near(w.x, 370));
    CHECK(near(w.y, 260));
    CHECK(!c.is_upright());
    Camera up = c.upright(800, 600);
    Point u = up.to_canvas(400, 300), m = c.to_canvas(400, 300);
    CHECK(up.is_upright());
    CHECK(up.zoom == 2);
    CHECK(near(u.x, m.x));
    CHECK(near(u.y, m.y));
    c.flip(123, 45);
    c.turn_to(0, 0, 0);
    CHECK(c.is_upright());
}

TEST_CASE("turning in steps goes to whole ones, and never adds up to more than half a turn") {
    Camera c;
    c.turn_to(0, 0, 0.1);
    c.turn_on(0, 0, 1);
    CHECK(near(c.turn, 0.261799, 0.00001));
    for (int i = 0; i < 30; i++) {
        c.turn_on(0, 0, 1);
        CHECK(std::abs(c.turn) < 3.1416);
    }
    for (int i = 0; i < 31; i++) c.turn_on(0, 0, -1);
    CHECK(near(c.turn, 0));
}

TEST_CASE("the reference numbers of the camera (24.1)") {
    Camera c{10, 20, 2, 0.5, true};
    CHECK(c.to_canvas(300, 200) == Point{-169.57993814397622, 35.84442539840681});
    CHECK(c.to_window(-50, 90) == Point{38.190332022256314, 180.39262329715655});
    CHECK(c.lean() == 0.5);
    CHECK(c.upright(800, 600) == Camera{-437.430343168705, -94.24772343728469, 2, 0, false});
    Camera fit = Camera::fit_of({0, 0, 3000, 1000}, 1280, 752);
    CHECK(fit == Camera{-166.66666666666674, -479.16666666666663, 0.384, 0, false});
}
