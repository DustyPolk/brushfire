// Tells how long the engine works for each picture while a fast hand paints with the brushes that come with the app: pace [SET or ID]...
//
// The hand goes 1500 px a second and tells its place 250 times a second, and there are 125 pictures in that time. Each brush paints at the
// size that it begins with and at its largest one. Beside the picture in the middle stands the one that only one in fifty is slower than.
// A screen with 144 Hz takes a picture every 7 ms.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <vector>

#include "paint/drawing.hpp"
#include "paint/library.hpp"

namespace {

using namespace paint;
using Clock = std::chrono::steady_clock;

constexpr uint64_t STEP_NS = 4'000'000;
constexpr int STEPS = 300, FIRST = 60;  // the first ones do not count, as the brush has to get going

struct Hand {
    uint64_t at_ns = 1'000'000'000;
    Touch at(double x, double y, double pressure) {
        at_ns += STEP_NS;
        return {x, y, float(pressure), 20, at_ns};
    }
};

// Something that a brush can work on which erases, blends or paints wet.
void cover(Drawing& d, Hand& hand) {
    Recipe wide;
    wide.size = 300;
    for (int i = 0; i < 100; i++) {
        const Touch t = hand.at(20 * i, 700 + 200 * std::sin(0.1 * i), 1);
        if (i == 0) d.press(fresh(std::make_shared<const Recipe>(wide)), 0x4080c0, Seen(1), t);
        else d.follow(t);
    }
    d.lift();
}

void measure(const Library::Shipped& shipped, float size) {
    Brush b = fresh(shipped.make);
    b.size = size;
    std::vector<double> took;  // for each picture, in milliseconds
    for (int round = 0; round < 2; round++) {
        Drawing d;
        Hand hand;
        if (b.make->does != Does::Paint || is_wet(b.make->glaze)) cover(d, hand);
        double spent = 0;
        for (int i = 0; i < STEPS; i++) {
            const double t = double(i) * double(STEP_NS) / 1e9;
            const Touch touch = hand.at(1500 * t, 700 + 300 * std::sin(5 * t), 0.6 + 0.4 * std::sin(9 * t));
            const auto before = Clock::now();
            if (i == 0) d.press(b, Colors(0x336699, 0x99ccff), Seen(1), touch);
            else d.follow(touch);
            if (i % 2 == 1) d.tick(hand.at_ns);
            spent += std::chrono::duration<double, std::milli>(Clock::now() - before).count();
            if (i % 2 == 0) continue;
            if (i > FIRST) took.push_back(spent);
            spent = 0;
        }
        d.lift();
    }
    std::sort(took.begin(), took.end());
    std::printf("%-20s %4.0f px %7.2f ms, one in fifty takes more than %6.2f ms\n", shipped.id.c_str(), double(size), took[took.size() / 2],
                took[took.size() * 98 / 100]);
    std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string_view> asked(argv + std::min(argc, 1), argv + argc);
    for (const Library::Shipped& s : shipped_brushes()) {
        auto is_it = [&](std::string_view name) { return s.id == name || s.set == name; };
        if (!asked.empty() && std::none_of(asked.begin(), asked.end(), is_it)) continue;
        measure(s, s.make->size);
        measure(s, s.make->most_size);
    }
}
