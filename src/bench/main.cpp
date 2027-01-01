// Tells how long the engine takes to lay one stamp and to paint one tile, to see what a change does to that: bench
//
// The stamps make a stroke, each turned a little further than the one before, and are laid tile by tile. Every number is
// the best of many runs. Beside it stands by how much the run in the middle was slower. If that is more than a few percent,
// the computer was busy with something else, and a second look is due.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>

#include "paint/finish.hpp"
#include "paint/numbers.hpp"
#include "paint/turns.hpp"

namespace {

using namespace paint;
using Work = std::function<void()>;

constexpr int STAMPS = 24;  // in a stroke
constexpr float SIZES[] = {20, 100, 500};

// One number of the table.
struct Cell {
    Work work;
    int parts = 1;  // it does what is asked for so many times
    int times = 0;  // in a run, so that one takes a millisecond at least
    std::vector<double> runs = {};  // how many microseconds each part took

    void run() {
        using Clock = std::chrono::steady_clock;
        auto time_of = [&](int n) {
            const auto begin = Clock::now();
            for (int i = 0; i < n; i++) work();
            return std::chrono::duration<double, std::micro>(Clock::now() - begin).count() / n;
        };
        const double once = time_of(1);  // and it brings back into the caches what others drove out
        if (times == 0) times = 1 + int(1000 / once);
        else for (int i = 0; i < 7; i++) runs.push_back(time_of(times) / parts);
    }
    void say() {
        std::sort(runs.begin(), runs.end());
        std::printf("%10.2f +%2.0f %%", runs.front(), (runs[runs.size() / 2] / runs.front() - 1) * 100);
    }
};

struct Row {
    const char* name;
    std::vector<Cell> cells;
};

// A round spot that is strongest in its middle, or a pattern that repeats.
Picture picture(bool spot) {
    constexpr int WIDE = 512;
    std::vector<uint8_t> pixels;
    for (int y = 0; y < WIDE; y++) for (int x = 0; x < WIDE; x++) {
        const float u = (float(x) + 0.5f) / (WIDE / 2) - 1, v = (float(y) + 0.5f) / (WIDE / 2) - 1;
        pixels.push_back(spot ? uint8_t(255 * std::max(1 - u * u - v * v, 0.0f)) : uint8_t((x * 7 ^ y * 5) & 255));
    }
    return std::make_shared<const Gray>(WIDE, WIDE, std::move(pixels));
}

// What a stroke gathers on a tile whose corner is at `x`, `y`.
struct Gathered {
    double x, y;
    std::vector<float> amount = std::vector<float>(AREA), color = std::vector<float>(4 * AREA), rim = std::vector<float>(AREA);
};

// Lays all stamps of a stroke. `lay` puts one on a tile.
Cell stroke(double size, double extent, std::function<void(Gathered&, Patch, double x, double y, int number)> lay) {
    const double gap = size / 10, reach = extent + 1;
    std::vector<Gathered> tiles;
    for (double y = 0; y < 2 * reach; y += SIDE) for (double x = 0; x < 2 * reach + STAMPS * gap; x += SIDE) tiles.push_back({x, y});
    return {[=]() mutable {
        for (Gathered& tile : tiles) for (int i = 0; i < STAMPS; i++) {
            const double x = reach + 0.3 + i * gap - tile.x, y = reach + 0.4 - tile.y;
            auto near = [](double at) { return int(clamp(std::floor(at), 0.0, double(SIDE))); };
            const Patch on{near(x - reach), near(y - reach), near(x + reach + 1), near(y + reach + 1)};
            if (on.x0 < on.x1 && on.y0 < on.y1) lay(tile, on, x, y, i);
        }
    }, STAMPS};
}

struct Kind {
    const char* name;
    Picture tip;
    float flat = 1;  // how high the picture is, as a part of its width
    Picture grain = {};
    bool color = false, rim = false;
};

Row row_of(const Kind& kind) {
    Row out{kind.name, {}};
    for (const float size : SIZES) {
        Kit kit;
        if (kind.tip) kit.tip = &kind.tip->tip(), kit.depth = &kind.tip->depth();
        if (kind.grain) kit.grain = &kind.grain->grain();
        Stamp stamp;
        stamp.round = tip_of(size / 2, 0);
        stamp.extent = kind.tip ? size / 2 * std::sqrt(1 + kind.flat * kind.flat) : stamp.round.extent;
        stamp.flow = 0.5f, stamp.ink[0] = 200;
        out.cells.push_back(stroke(double(size), double(stamp.extent), [=](Gathered& tile, Patch on, double x, double y, int i) mutable {
            const Point way = heading(double(i) / STAMPS);
            const float c = float(way.x), s = float(way.y), across = 2 / size, down = across / kind.flat;
            stamp.x = x, stamp.y = y;
            stamp.tip = {c * across, s * across, -s * down, c * down};
            stamp.grain = {c, s, -s, c}, stamp.grain_x = float(i) * size / 10;
            lay_stamp({tile.amount.data(), kind.color ? tile.color.data() : nullptr, kind.rim ? tile.rim.data() : nullptr}, on, kit, stamp, 0, 0);
        }));
    }
    return out;
}

// A tile that is covered everywhere, and has a color of its own in every pixel.
struct Covered {
    std::vector<float> amount, across;
    Pixels before, to = Pixels(AREA);
    Noise noise{0, 0, 1};

    Covered() {
        for (int i = 0; i < AREA; i++) {
            amount.push_back(float(i % SIDE + i / SIDE + 1) / 512);
            across.push_back(float(i % SIDE + 1) / 256);
            before.push_back(0xff000000u | uint32_t(i) * 0x9e3779b1u >> 8);
        }
    }
    Row row(const char* name, Finish how, bool rim = false, bool second = false) {
        how.noise = &noise;
        return {name, {{[=, this] {
            finish(to.data(), before, {amount.data(), nullptr, rim ? across.data() : nullptr}, second ? across.data() : nullptr, ALL, how);
        }}}};
    }
};

// The rows take turns, so that a while in which the computer is busy does not spoil one of them.
void say(const char* title, std::vector<Row> rows) {
    for (int turn = 0; turn < 8; turn++) for (Row& row : rows) for (Cell& cell : row.cells) cell.run();
    std::printf("%-32s", title);
    if (rows[0].cells.size() > 1) for (const float size : SIZES) std::printf("%13.0f px", double(size));
    for (Row& row : rows) {
        std::printf("\n%-32s", row.name);
        for (Cell& cell : row.cells) cell.say();
    }
    std::puts("\n");
}

}  // namespace

int main() {
    const Picture spot = picture(true), pattern = picture(false);
    Row dabs{"round and soft, by lay_dab", {}};
    for (const float size : SIZES) {
        const Tip tip = tip_of(size / 2, 0);
        dabs.cells.push_back(stroke(double(size), double(tip.extent), [tip](Gathered& tile, Patch on, double x, double y, int) {
            lay_dab(tile.amount.data(), on, {float(x), float(y), tip, 0.5f, 1}, {});
        }));
    }
    say("One stamp, in microseconds",
        {dabs, row_of({"round and soft", {}}), row_of({"picture", spot}), row_of({"picture, flat 4:1", spot, 0.25f}),
         row_of({"picture, moving grain", spot, 1, pattern}), row_of({"picture, colors", spot, 1, {}, true}),
         row_of({"picture, rim", spot, 1, {}, false, true})});

    Covered tile;
    Finish plain;
    plain.paint = 0xff3264c8, plain.opacity = 0.8f;
    Finish grain = plain, edges = plain, multiply = plain, luminosity = plain;
    grain.grain = &pattern->grain(), grain.lies = {1, 0, 0, 1};
    edges.wet = edges.burnt = 0.5f;
    multiply.tone = Tone::Multiply, luminosity.tone = Tone::Luminosity;
    const Work first = [&] { blend(tile.to.data(), tile.before, tile.amount.data(), ALL, plain.paint, plain.opacity, false, {}, &tile.noise); };
    say("One tile, in microseconds",
        {Row{"blend", {{first}}}, tile.row("finish, plain", plain), tile.row("finish, still grain", grain),
         tile.row("finish, second brush", plain, false, true), tile.row("finish, wet and burnt edges", edges, true),
         tile.row("finish, Multiply", multiply), tile.row("finish, Luminosity", luminosity)});
}
