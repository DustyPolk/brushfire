// What a brush is made of: its settings, the line that bends its pressure, its pictures, angles and chance.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>

#include "paint/brush.hpp"
#include "paint/chance.hpp"
#include "paint/recipe.hpp"
#include "paint/turns.hpp"

using namespace paint;

TEST_CASE("every setting has a key and words of its own, and keeps to its limits") {
    std::set<std::string> keys;
    for (const Setting& s : settings()) {
        CAPTURE(s.key);
        CHECK(keys.insert(s.key).second);
        CHECK(setting(s.key) == &s);
        CHECK(std::string(s.name).size() >= 3);
        CHECK(std::string(s.says).size() >= 8);
        CHECK(std::string(s.says).back() == '.');
        CHECK(s.least < s.most);
        const float usual = s.get(Recipe{});
        CHECK(usual >= s.least);
        CHECK(usual <= s.most);
        Recipe r;
        for (float v : {s.least, s.most, usual}) {
            s.set(r, v);
            CHECK(s.get(r) == v);
        }
        s.set(r, s.most + 1000);
        CHECK(s.get(r) == s.most);
        s.set(r, s.least - 1000);
        CHECK(s.get(r) == s.least);
        s.set(r, std::numeric_limits<float>::infinity());
        CHECK(s.get(r) == s.most);
        s.set(r, std::numeric_limits<float>::quiet_NaN());
        CHECK(s.get(r) == usual);
        CHECK(r == Recipe{});  // no other one has changed
        if (s.unit == Unit::Choice) CHECK(s.choices.size() == size_t(s.most) + 1);
        if (s.unit == Unit::Switch) CHECK(s.most == 1);
    }
    CHECK(setting("no such thing") == nullptr);
}

TEST_CASE("a slider goes from one end of a setting to the other, and back") {
    for (const Setting& s : settings()) {
        CAPTURE(s.key);
        CHECK(value_at(s, 0) == doctest::Approx(double(s.least)));
        CHECK(value_at(s, 1) == doctest::Approx(double(s.most)));
        CHECK(value_at(s, -5) == value_at(s, 0));
        CHECK(value_at(s, 5) == value_at(s, 1));
        float last = value_at(s, 0);
        for (double place = 0.05; place < 1; place += 0.05) {
            const float v = value_at(s, place);
            CHECK(v > last);
            CHECK(place_of(s, v) == doctest::Approx(place).epsilon(0.001));
            last = v;
        }
    }
}

TEST_CASE("recipes are the same if all that is in them is, whoever holds them") {
    auto made = [] {
        Recipe inner;
        inner.name = "Speckles";
        inner.tip = std::make_shared<Gray>(2, 2, std::vector<uint8_t>{0, 90, 200, 255});
        Recipe r;
        r.grain = std::make_shared<Gray>(1, 2, std::vector<uint8_t>{7, 8});
        r.second = std::make_shared<Recipe>(inner);
        r.pressure = Bend({{0, 0.2f}, {1, 1}});
        return r;
    };
    const Recipe a = made();
    Recipe b = made();
    CHECK(a == b);
    CHECK(a.grain != nullptr);
    b.grain = std::make_shared<Gray>(1, 2, std::vector<uint8_t>{7, 9});
    CHECK(a != b);
    b = made();
    Recipe other = *b.second;
    other.spacing = 0.5f;
    b.second = std::make_shared<Recipe>(other);
    CHECK(a != b);
    b.second = nullptr;
    CHECK(a != b);
}

TEST_CASE("the recipes of the six first brushes are within the limits") {
    for (int i = 0; i < TOOLS; i++) {
        const Recipe& r = *basic(Tool(i));
        CAPTURE(r.name);
        for (const Setting& s : settings()) {
            CAPTURE(s.key);
            CHECK(s.get(r) >= s.least);
            CHECK(s.get(r) <= s.most);
        }
    }
}

TEST_CASE("what is left under an influence is exact where people type round numbers") {
    CHECK(swayed(0, 0) == 1);
    CHECK(swayed(0, 0.3f) == 1);
    CHECK(swayed(1, 0) == 0);
    CHECK(swayed(1, 1) == 1);
    CHECK(swayed(0.6f, 0) == 0.4f);
    CHECK(swayed(0.3f, 0) == 0.7f);
    CHECK(swayed(-1, 0) == 1);
    CHECK(swayed(-1, 1) == 0);
    CHECK(swayed(-0.25f, 1) == 0.75f);
}

TEST_CASE("a bent line goes through its knots and never beyond them") {
    CHECK(Bend().is_straight());
    CHECK(Bend().at(0.3f) == 0.3f);
    CHECK(Bend().at(-1) == 0);
    CHECK(Bend().at(2) == 1);
    const Bend b({{0, 0}, {0.2f, 0.6f}, {0.5f, 0.6f}, {0.7f, 0.1f}, {1, 1}});
    CHECK(!b.is_straight());
    for (Bend::Knot k : b.knots()) CHECK(b.at(k.x) == doctest::Approx(k.y));
    for (size_t i = 0; i + 1 < b.knots().size(); i++) {
        const Bend::Knot from = b.knots()[i], to = b.knots()[i + 1];
        for (float t = 0; t <= 1; t += 0.05f) {
            const float y = b.at(from.x + (to.x - from.x) * t);
            CHECK(y >= std::min(from.y, to.y));
            CHECK(y <= std::max(from.y, to.y));
        }
    }
    // Whatever a file says.
    const float nan = std::numeric_limits<float>::quiet_NaN(), endless = std::numeric_limits<float>::infinity();
    CHECK(Bend(std::vector<Bend::Knot>{}).is_straight());
    CHECK(Bend(std::vector<Bend::Knot>{{0.5f, 0.5f}}).is_straight());
    CHECK(Bend({{nan, 0.5f}, {0, 1}}).is_straight());
    const Bend odd({{endless, nan}, {-endless, 1}, {0.5f, 3}});
    for (float x = 0; x <= 1; x += 0.1f) {
        CHECK(odd.at(x) >= 0);
        CHECK(odd.at(x) <= 1);
    }
    CHECK(Bend(std::vector<Bend::Knot>(100, {0.5f, 0.5f})).is_straight());
}

TEST_CASE("angles are right to more than a millionth of a turn") {
    for (int i = -40; i <= 40; i++) {
        const double t = i / 16.0 + 0.013, a = t * 2 * std::numbers::pi;
        const Point h = heading(t);
        CHECK(std::abs(h.x - std::cos(a)) < 1e-12);
        CHECK(std::abs(h.y - std::sin(a)) < 1e-12);
        CHECK(std::abs(std::remainder(turns_of(times(h, 7)) - t, 1.0)) < 1e-9);
    }
    CHECK(heading(0) == Point{1, 0});
    CHECK(turns_of({0, 0}) == 0);
    CHECK(turns_of({0, 5}) == 0.25);
    CHECK(turns_of({-3, 0}) == 0.5);
    CHECK(turn_between(0.9, 0.1, 0.5) == doctest::Approx(1.0));
    CHECK(turn_between(0.1, 0.9, 0.5) == doctest::Approx(0.0));
}

TEST_CASE("chance is even, and each thing has its own") {
    double sum = 0, along = 0, with_next = 0, with_other = 0;
    std::map<int, int> parts;
    const int n = 20000;
    for (int i = 0; i < n; i++) {
        const float a = chance(7, uint32_t(i), Luck::Size), next = chance(7, uint32_t(i + 1), Luck::Size), other = chance(7, uint32_t(i), Luck::Opacity);
        CHECK_UNARY(a >= 0 && a < 1);
        sum += double(a);
        along += double(a) * i / n;
        with_next += double((a - 0.5f) * (next - 0.5f));
        with_other += double((a - 0.5f) * (other - 0.5f));
        parts[int(a * 10)]++;
    }
    CHECK(sum / n == doctest::Approx(0.5).epsilon(0.02));
    CHECK(along / n == doctest::Approx(0.25).epsilon(0.02));
    CHECK(std::abs(with_next / n) < 0.002);
    CHECK(std::abs(with_other / n) < 0.002);
    for (auto [part, count] : parts) CHECK(count == doctest::Approx(n / 10).epsilon(0.1));
    CHECK(chance(7, 3, Luck::Size) != chance(8, 3, Luck::Size));
}

TEST_CASE("a copy gets the next number") {
    CHECK(next_name("Ink") == "Ink 2");
    CHECK(next_name("Ink 2") == "Ink 3");
    CHECK(next_name("Ink 9") == "Ink 10");
    CHECK(next_name("6B") == "6B 2");
    CHECK(next_name("") == " 2");
    CHECK(next_name("12") == "12 2");
    CHECK(next_name("Ink 99999999999999999999") == "Ink 99999999999999999999 2");
}
