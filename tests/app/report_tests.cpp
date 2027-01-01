// The panel for what is too long for a note.
#include "app/acting.hpp"

using namespace app;
using paint::Point;

namespace {

constexpr Panel REPORT = Panel::Report;

Report with_rows(size_t n) {
    Report out{"Not everything was imported", {}};
    for (size_t i = 0; i < n; i++) out.rows.push_back({"Row " + std::to_string(i), i % 2 == 0});
    return out;
}
// The first and the last row that can be read.
std::string first(const App& a) { return ReportFace::of(a).rows.front().text; }
std::string last(const App& a) { return ReportFace::of(a).rows.back().text; }

}  // namespace

TEST_CASE("a report is as high as what it has to say, and in the middle of the window") {
    App a = small();
    CHECK_FALSE(a.frame(REPORT));
    a.tell(with_rows(2));
    REQUIRE(a.frame(REPORT));
    const Frame few = *a.frame(REPORT);
    CHECK(few.x + few.w / 2 == doctest::Approx(a.w / 2).epsilon(0.01));
    CHECK(few.y + few.h / 2 == doctest::Approx(a.h / 2).epsilon(0.01));
    CHECK(first(a) == "Row 0");
    CHECK(last(a) == "Row 1");
    a.tell(with_rows(5));
    CHECK(a.frame(REPORT)->h > few.h);
    CHECK(last(a) == "Row 4");
}

TEST_CASE("a long report is read with the wheel or its bar, in a small window too") {
    for (double high : {800.0, 300.0}) {
        App a(1280, high, 1);
        a.tell(with_rows(100));
        const Frame f = *a.frame(REPORT);
        CHECK(f.y >= BAR_H);
        CHECK(f.y + f.h <= a.h);
        const Hand over = hand(f.x + 50, f.y + 60, 0);
        CHECK(first(a) == "Row 0");
        a.wheel(0, -1, over);
        CHECK(first(a) == "Row 3");
        a.wheel(0, -1000, over);
        CHECK(last(a) == "Row 99");
        a.wheel(0, 1000, over);
        CHECK(first(a) == "Row 0");
        const Point bar = middle_of(a, REPORT, {What::ReportBar});
        drag(a, bar.x, bar.y, bar.x, f.y + f.h);
        CHECK(last(a) == "Row 99");
        drag(a, bar.x, bar.y, bar.x, f.y);
        CHECK(first(a) == "Row 0");
        // The next one begins at its beginning.
        a.wheel(0, -1000, over);
        a.tell(with_rows(50));
        CHECK(first(a) == "Row 0");
    }
}

TEST_CASE("a report is moved like the other panels, and is all in sight again when the window gets another size") {
    App a = small();
    a.tell(with_rows(8));
    const Frame f = *a.frame(REPORT);
    drag(a, f.x + 50, f.y + 5, f.x + 90, f.y + 45);
    CHECK(a.frame(REPORT)->x == f.x + 40);
    CHECK(a.frame(REPORT)->y == f.y + 40);
    for (const auto& [w, h] : {std::pair{600, 250}, std::pair{2560, 1440}}) {
        a.resize(w, h, 1);
        const Frame now = *a.frame(REPORT);
        CHECK(now.y >= BAR_H);
        CHECK(now.y + now.h <= a.h);
        CHECK(now.x + now.w / 2 == doctest::Approx(a.w / 2).epsilon(0.01));
    }
}

TEST_CASE("a report goes with its cross, with Escape and with Tab, and does not come back by itself") {
    App a = small();
    a.open_library();
    const auto ways = {+[](App& b) { click_on(b, REPORT, Spot::close(REPORT)); }, +[](App& b) { plain(b, KEY_ESCAPE); },
                       +[](App& b) { plain(b, KEY_TAB); }};
    for (auto* way : ways) {
        a.tell(with_rows(3));
        REQUIRE(a.frame(REPORT));
        way(a);
        CHECK_FALSE(a.frame(REPORT));
        if (way != *(ways.end() - 1)) CHECK(a.frame(Panel::Library));
    }
    plain(a, KEY_TAB);
    CHECK_FALSE(a.frame(REPORT));
    CHECK(a.frame(Panel::Brushes));
}

TEST_CASE("nothing on a report paints on the canvas below") {
    App a = small();
    a.tell(with_rows(10));
    const Frame f = *a.frame(REPORT);
    drag(a, f.x + 40, f.y + 60, f.x + 200, f.y + 100);
    CHECK(is_clean(a));
}
