// What is seen of a stroke or a shape while it goes on, and that its pixels do not depend on that.
#include <doctest.h>

#include <cmath>
#include <random>
#include <vector>

#include "recipes.hpp"
#include "strokes.hpp"

using namespace recipes;
using namespace strokes;

TEST_CASE("the pixels of a stroke do not depend on which pictures of it were shown") {
    Recipe r = everything();
    SUBCASE("with everything at once") {}
    SUBCASE("rubbing out") { r.does = Does::Erase; }
    SUBCASE("blending") { r = blended(); }
    SUBCASE("mixing with what is there") { r = everything_wet(); }
    SUBCASE("mixing and going on beyond the opacity, with stamps that go over into each other") {
        r = everything_wet(), r.glaze = Glaze::IntenseBlending;
        r.attack = 1, r.lateral_jitter = 0, r.linear_jitter = 0, r.count = 1;
    }
    SUBCASE("mixing and spraying") { r = everything_wet(), r.sprays = true; }
    SUBCASE("wet paint that runs around a tip much narrower than its square") {
        r = {}, r.glaze = Glaze::UniformBlending, r.blur = 0.6f, r.roundness = 0.4f;
        r.tip = picture(6, 64, [](double, double) { return 1.0; });
    }
    SUBCASE("spraying") { r.sprays = true; }
    SUBCASE("light glaze") { r.glaze = Glaze::Light; }
    SUBCASE("a still grain") { r.grain_moves = false, r.grain_cut = Cut::LinearHeight; }
    SUBCASE("light and shade") { r.tip_light = 0.8f, r.grain_light = 0.5f; }
    SUBCASE("light and shade of a still grain, for a dense stroke of things") {
        r = {}, r.tip = BLOT, r.tip_light = 1, r.grain = GRAIN, r.grain_light = 0.5f;
    }
    SUBCASE("a round tip") {
        r.tip = {}, r.hard = 0.3f;
        r.roundness = 1, r.pressure_roundness = r.tilt_roundness = r.roundness_jitter = r.width_jitter = 0;
    }
    SUBCASE("a plain brush that tapers and sprays") {
        r = {}, r.hard = 0.5f, r.sprays = true;
        r.taper_start = 1, r.taper_end = 4, r.taper_opacity = 0.5f;
    }
    std::mt19937 bits(9);
    struct Round { float size, smooth; double pace; };
    for (const Round& round : {Round{2, 0, 5}, Round{20, 0.8f, 5}, Round{8, 0.5f, 30}}) {  // the last one swings off where the line was shown ahead
        CAPTURE(round.size);
        Brush b = held(r, round.size);
        b.smooth = round.smooth, b.opacity = 0.7f;
        const std::vector<Touch> touches = restless(uint32_t(round.size), 30, {0, 60}, round.pace);
        const uint64_t alone = drawn(b, touches);
        CHECK(drawn(b, touches, [] { return 1; }) == alone);
        CHECK(drawn(b, touches, [&] { return int(bits() % 4); }) == alone);
    }
}

TEST_CASE("the pixels of a large stroke do not depend on that either, though it is laid in portions") {
    Recipe r = everything();
    SUBCASE("with everything at once") {}
    SUBCASE("mixing with what is there") { r = everything_wet(); }
    SUBCASE("blending") { r = blended(); }
    SUBCASE("blending with a finger") { r = *basic(Tool::Blend); }
    std::mt19937 bits(9);
    const std::vector<Touch> touches = restless(3, 12, {0, 60}, 300);
    const uint64_t alone = drawn(held(r, 300), touches);
    CHECK(drawn(held(r, 300), touches, [] { return 1; }) == alone);
    CHECK(drawn(held(r, 300), touches, [&] { return int(bits() % 3); }) == alone);
}

TEST_CASE("a line is shown up to the hand, but one of a slow brush only as far as there is time for") {
    auto ends = [](Glaze glaze) {  // where it does while it is drawn, and in the end
        Recipe r;
        r.glaze = glaze, r.spacing = 0.05f, r.taper_end = 5, r.taper_size = 0.5f;
        Drawing d;
        uint64_t at = START;
        d.press(held(r, 300), BLACK, 1, {0, 0, 1.0f, 0, at});
        for (double x = 100; x <= 3000; x += 100) d.follow({x, 0, 1.0f, 0, at += 8 * MS}), d.tick(at);
        const int64_t shown = d.bounds()->x1;
        d.lift();
        return std::pair{shown, d.bounds()->x1};
    };
    const auto [quick, quick_end] = ends(Glaze::Uniform);
    const auto [slow, slow_end] = ends(Glaze::UniformBlending);
    CHECK(quick > 3000);
    CHECK(slow > 1500);
    CHECK(slow < 2800);
    CHECK(slow_end == doctest::Approx(quick_end).epsilon(0.01));
}

TEST_CASE("a stroke is shown with its end, and that end moves on with it") {
    Recipe r;
    r.taper_start = 1, r.taper_end = 4;
    Drawing d;
    const std::vector<Point> places = line({0, 0}, {400, 0});
    uint64_t at = START;
    d.press(held(r, 30), BLACK, 1, {0, 0, 1.0f, 0, at});
    for (const Point& p : places) {
        d.follow({p.x, p.y, 1.0f, 0, at += 8 * MS});
        d.tick(at);
        if (p.x < 200) continue;
        CHECK(thickness(d, int64_t(p.x) - 125, -40, 40) == 30);
        CHECK(thickness(d, int64_t(p.x) - 60, -40, 40) == doctest::Approx(30 * (0.6 * 0.75 + 0.4 * std::sqrt(0.75))).epsilon(0.1));
        CHECK(thickness(d, int64_t(p.x) - 2, -40, 40) <= 4);
    }
    d.lift();
}

TEST_CASE("an airbrush goes on for as long as it rests, also if it waits for the end of its stroke") {
    Recipe r;
    r.sprays = true, r.hard = 0, r.flow = 0.05f, r.spacing = 0.5f, r.taper_end = 3, r.taper_size = 0.5f;
    auto rested = [&](uint64_t seconds, uint64_t beat) {  // with a picture every so many milliseconds
        Drawing d;
        uint64_t at = START;
        d.press(held(r, 20), BLACK, 1, {0, 0, 1.0f, 0, at});
        auto go = [&](int from, int to) {
            for (int x = from; x <= to; x += 5) d.follow({double(x), 0, 1.0f, 0, at += 8 * MS});
        };
        go(5, 100);
        const uint64_t from = at, until = at + seconds * 1000 * MS;
        for (uint64_t t = from + beat * MS; t < until; t += beat * MS) d.tick(t);
        at = until;
        go(105, 200);
        d.lift();
        return std::pair{hash_of(d), alpha(d, 100, 0)};
    };
    CHECK(rested(0, 16).second < 60);
    CHECK(rested(2, 16).second > 120);
    for (uint64_t seconds : {2, 50}) CHECK(rested(seconds, 16) == rested(seconds, 700));
}

TEST_CASE("a large shape takes several pictures, and is seen as it was until it is done") {
    Recipe r = everything_wet();
    SUBCASE("painting") { r.spacing = 0.03f; }
    SUBCASE("blending") { r = blended(), r.spacing = 0.03f; }
    SUBCASE("blending with a finger") { r = *basic(Tool::Blend); }
    auto shape = [](double x) { return Shape::line({x, 0}, {x + 900, 700}, false); };
    auto begin = [&](Drawing& d, double x) {
        underpaint(d);
        d.begin_shape(shape(x), held(r, 300), PAINTS, 1);
    };
    struct Seen { int pictures = 0, news = 0; };  // until it is done, and in how many of them there was something new
    auto wait = [](Drawing& d) {
        Seen out;
        while (d.is_behind()) {
            const uint64_t was = hash_of(d);
            d.tick(0);
            out.pictures++, out.news += hash_of(d) != was;
        }
        return out;
    };
    auto alone = [&](double x) {
        Drawing d;
        begin(d, x);
        wait(d);
        return hash_of(d);
    };
    Drawing d;
    begin(d, 0);
    const Seen first = wait(d);
    CHECK(first.pictures > 1);
    CHECK(first.news == 1);
    // While the hand pulls it on there is something new now and then, and once it lets go only the last one counts.
    for (bool pulled : {true, false}) {
        d.reshape(shape(200));
        d.tick(0);
        d.reshape(shape(300));
        if (!pulled) d.lift();
        CHECK(wait(d).news == (pulled ? 2 : 1));
        CHECK(hash_of(d) == alone(300));
        d.reshape(shape(0));
        wait(d);
    }
    // If something else comes next, that waits until all is there.
    Drawing at_once;
    begin(at_once, 0);
    d.reshape(shape(300));
    d.tick(0);
    d.reshape(shape(0));
    for (Drawing* one : {&d, &at_once}) one->settle();
    CHECK(hash_of(d) == hash_of(at_once));
}
