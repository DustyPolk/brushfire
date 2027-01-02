// What a stamp leaves on a tile.
#include <latch>
#include <thread>

#include "doctest.h"
#include "paint/stamp.hpp"
#include "paint/turns.hpp"
#include "plain.hpp"

using namespace paint;
using plain::Any;

namespace {

constexpr Glaze GLAZES[] = {Glaze::Light, Glaze::Uniform, Glaze::Intense, Glaze::Heavy, Glaze::UniformBlending, Glaze::IntenseBlending};

// A stamp with a picture that is so wide and high, turned by so many turns.
Stamp picture_at(double x, double y, double wide, double high, double turns = 0) {
    const Point way = heading(turns);
    Stamp s;
    s.x = x, s.y = y, s.extent = float(length({wide, high}) / 2);
    s.tip = {float(way.x * 2 / wide), float(way.y * 2 / wide), float(-way.y * 2 / high), float(way.x * 2 / high)};
    return s;
}
Stamp round_at(double x, double y, Tip tip) {
    Stamp s;
    s.x = x, s.y = y, s.round = tip, s.extent = tip.extent;
    return s;
}

// A round tip as a picture, as large as `tip_of(radius, hard)`: a quarter of the strength is left at the same places.
Stamp flattened_at(double x, double y, double radius, float hard) {
    const Tip tip = tip_of(1000, hard);
    const double wide = radius * double(tip.core + 1.177f * tip.shoulder) / 500 / double(round_picture(hard)->reach());
    return picture_at(x, y, wide, wide);
}

struct Gathered {
    std::vector<float> amount = std::vector<float>(AREA), color = std::vector<float>(4 * AREA), rim = std::vector<float>(AREA);
    Planes planes(bool colors = false, bool rims = false) { return {amount.data(), colors ? color.data() : nullptr, rims ? rim.data() : nullptr}; }
    bool operator==(const Gathered&) const = default;
};
// What one stamp covers of a tile that was empty.
std::vector<float> covered(const Kit& kit, const Stamp& s) {
    std::vector<float> amount(AREA);
    lay_stamp({amount.data()}, ALL, kit, s, 0, 0);
    return amount;
}
double sum(const std::vector<float>& all) {
    double out = 0;
    for (float v : all) out += double(v);
    return out;
}
double apart(const std::vector<float>& a, const std::vector<float>& b) {
    double most = 0;
    for (size_t i = 0; i < a.size(); i++) most = std::max(most, std::abs(double(a[i]) - double(b[i])));
    return most;
}

// Something like the letter R, which looks different however it is turned or mirrored.
double letter(double x, double y) {
    const double around = length({(x + 0.3) / 0.85, (y + 0.4) / 0.45}), inside = length({(x + 0.3) / 0.55, (y + 0.4) / 0.2});
    const bool stem = std::abs(x + 0.47) < 0.15 && std::abs(y) < 0.85, bowl = x > -0.4 && around < 1 && inside > 1;
    return stem || bowl || (y > 0 && y < 0.85 && std::abs(x + 0.1 - 0.76 * y) < 0.17) ? 1 : 0;
}
// Strongest in the middle, with soft spots all over.
double cloud(double x, double y) {
    return (1 - smoothstep(0.4, 1, length({x, y}))) * (0.7 + 0.3 * std::sin(x * 17) * std::cos(y * 13 + x * 5));
}

}  // namespace

TEST_CASE("a round stamp covers what a dab does, bit for bit") {
    Any any;
    const std::vector<float> parts = any.parts(2 * AREA);
    for (int turn = 0; turn < 200; turn++) {
        const Tip tip = any.one_in(10) ? PIXEL : tip_of(any.real(0.1f, turn % 2 ? 250.0f : 8.0f), any.one_in(3) ? 1 : any.real(0, 1));
        Stamp s = round_at(any.real(-80, 336), any.real(-80, 336), tip);
        s.flow = any.one_in(3) ? 1 : any.real(0.01f, 1), s.opacity = any.one_in(3) ? 1 : any.real(0.01f, 1), s.halvings = any.whole(0, 3);
        std::vector<float> here = any.some(parts), there = here;
        lay_stamp({here.data()}, ALL, {}, s, 0, 0);
        lay_dab(there.data(), ALL, {float(s.x), float(s.y), tip, s.flow, s.opacity, s.halvings}, {});
        CHECK((here == there));
    }
}

TEST_CASE("a stamp leaves on each pixel what the formulas say") {
    Any any;
    // Each pixel sees one texel of both pictures, so nothing is lost between them.
    const Picture tip = any.picture(256, 256), grain = any.picture(256, 256);
    const std::vector<float> parts = any.parts(6 * AREA);
    for (int turn = 0; turn < 90; turn++) {
        const int dx = any.whole(-60, 60), dy = any.whole(-60, 60), gx = any.whole(0, 255), gy = any.whole(0, 255);
        const bool colors = any.one_in(2), rims = any.one_in(2), grainy = any.one_in(2), lit = any.one_in(2);
        Kit kit{GLAZES[turn % 6], &tip->tip(), rims ? &tip->depth() : nullptr, grainy ? &grain->grain() : nullptr, Cut(turn % 15)};
        if (lit) kit.tip = &tip->lit().solid, kit.light = &tip->lit().light, kit.tip_light = any.part();
        if (any.one_in(2)) kit.grain_light = any.part();
        kit.grain_gain = any.one_in(2) ? 1 : any.real(0.5f, 3), kit.grain_lift = any.one_in(2) ? 0 : any.real(-1, 0.5f);
        Stamp s = picture_at(128 + dx, 128 + dy, 256, 256);
        s.flow = any.one_in(3) ? 1 : any.real(0.01f, 1), s.opacity = any.one_in(3) ? 1 : any.real(0.01f, 1), s.halvings = any.whole(-3, 3);
        s.gain = any.one_in(2) ? 1 : any.real(1, 20), s.depth = any.part();
        for (float& v : s.ink) v = any.real(0, 255);
        s.grain = {1, 0, 0, 1}, s.grain_x = float(gx), s.grain_y = float(gy);
        Gathered tile{any.some(parts), any.some(parts, 4 * AREA), any.some(parts)};
        const Gathered before = tile;
        lay_stamp(tile.planes(colors, rims), ALL, kit, s, 0, 0);

        auto at = [](const Copies& of, int x, int y) { return of.levels[0].first()[y * of.levels[0].stride + x] / 32767.0; };
        double worst = 0;
        for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) {
            const size_t i = size_t(y * SIDE + x);
            const int u = x - dx, v = y - dy;
            plain::Gathered want{double(before.amount[i]), {}, double(before.rim[i])};
            for (size_t k = 0; k < 4; k++) want.color[k] = double(before.color[i + k * AREA]);
            if (u >= 0 && v >= 0 && u < 256 && v < 256) {
                double t = at(tip->tip(), u, v);
                const double deep = t > 0 && rims ? at(tip->depth(), u, v) : 0;
                const double m = at(grain->grain(), (u + 128 + gx) & 255, (v + 128 + gy) & 255) * double(kit.grain_gain) + double(kit.grain_lift);
                double shade = grainy ? plain::shade(m, double(kit.grain_light)) : 0;
                if (lit) shade = clamp(shade + plain::shade((t - 0.25) / 0.75, double(kit.tip_light)), -1.0, 1.0);
                if (lit) t += (std::min(4 * t, 1.0) - t) * std::min(4 * double(kit.tip_light), 1.0);
                if (grainy) t = plain::cut(kit.cut, t, plain::part(m), double(s.depth));
                plain::lay(want, kit.glaze, s, t, deep, shade);
            }
            worst = std::max(worst, std::abs(want.amount - double(tile.amount[i])));
            if (rims) worst = std::max(worst, std::abs(want.rim - double(tile.rim[i])));
            for (size_t k = 0; colors && k < 4; k++)
                worst = std::max(worst, std::abs(want.color[k] - double(tile.color[i + k * AREA])) / (k < 3 ? 255 : 1));
        }
        CAPTURE(turn);
        CHECK(worst < (lit ? 4e-5 : 2e-5));  // the parts of `Gray::Lit` are rounded once more
    }
}

TEST_CASE("a picture is read as it lies: as large, as flat and as far turned as the stamp") {
    Any any;
    for (int turn = 0; turn < 60; turn++) {
        // Some tips have only a spot somewhere, and nothing around it.
        const Point spot{double(any.real(-1, 1)), double(any.real(-1, 1))};
        const double much = double(any.real(0.02f, 0.5f));
        const Picture tip = turn % 6 == 1 ? plain::picture(any.whole(20, 300), [&](double x, double y) { return length({x - spot.x, y - spot.y}) < much; })
                                          : any.picture(any.whole(1, 300), any.whole(1, 300));
        const Picture grain = any.picture(any.whole(1, 300), any.whole(1, 300));
        const double wide = std::exp(any.real(-1.5f, 6.5f)), high = wide * std::exp(double(any.real(-4, 0)));
        Stamp s = picture_at(any.real(-60, 316), any.real(-60, 316), wide, high, any.real(-1, 1));
        const Copies& of = turn % 2 ? tip->tip() : grain->grain();
        const double half = of.levels[0].w / 2.0;
        Kit kit;
        if (turn % 2) kit.tip = &of;
        else {
            // A round tip that is solid all over the tile, and what is left of it is the grain.
            const Point way = heading(double(any.real(0, 1)));
            const double scale = std::exp(double(any.real(-3, 3))), flat = std::exp(double(any.real(0, 3)));
            s = round_at(any.real(0, 256), any.real(0, 256), tip_of(2000, 1));
            s.grain = {float(way.x * scale), float(-way.y * scale), float(way.y * scale * flat), float(way.x * scale * flat)};
            s.grain_x = any.real(0, 500), s.grain_y = any.real(0, 500);
            kit.grain = &of;
        }
        const std::vector<float> here = covered(kit, s);
        const Turned& way = turn % 2 ? s.tip : s.grain;
        const Point middle = turn % 2 ? Point{half, of.levels[0].h / 2.0} : Point{double(s.grain_x), double(s.grain_y)};
        const plain::Seen seen(of, turn % 2 == 0, way, turn % 2 ? half : 1, middle);
        double worst = 0;
        for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) {
            worst = std::max(worst, std::abs(seen.at(x + 0.5 - s.x, y + 0.5 - s.y) - double(here[size_t(y * SIDE + x)])));
        }
        CAPTURE(turn);
        CHECK(worst < 0.01);  // places are rounded to 1/65536 of a texel, for each pixel on the way from the middle of the stamp
    }
}

TEST_CASE("a stamp looks like the picture, whatever its size") {
    const Picture sharp = plain::picture(512, letter), soft = plain::picture(300, cloud);
    // How far off the pixels may be, for both pictures. A stamp that lies an eighth of a pixel beside its place is off by more.
    struct { double wide, high, turns, sharp, soft; } cases[] = {
        {240, 240, 0.08, 0.033, 0.001}, {180, 180, 0.3, 0.03, 0.001}, {97, 97, 0, 0.034, 0.002},    {60, 60, 0.61, 0.065, 0.006},
        {25, 25, 0.13, 0.065, 0.013},   {12, 12, 0.9, 0.09, 0.022},   {5, 5, 0.4, 0.06, 0.016},     {200, 50, 0.1, 0.02, 0.001},
        {150, 9, 0.33, 0.045, 0.002},   {80, 3, 0.77, 0.05, 0.005},   {90, 12, 0.13, 0.02, 0.001},  {20, 4, 0.125, 0.03, 0.003},
        {40, 2, 0.125, 0.07, 0.009}};
    for (const auto& c : cases) for (const Picture& picture : {sharp, soft}) {
        const Copies::Level& l = picture->tip().levels[0];
        Kit kit{Glaze::Uniform, &picture->tip()};
        const Stamp s = picture_at(127.3, 128.9, c.wide, c.high, c.turns);
        const std::vector<float> here = covered(kit, s);
        // The mean of the picture over each pixel.
        double squares = 0, inside = 0;
        for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) {
            constexpr int FINE = 12;
            double mean = 0;
            for (int j = 0; j < FINE; j++) for (int i = 0; i < FINE; i++) {
                const double dx = x + (i + 0.5) / FINE - s.x, dy = y + (j + 0.5) / FINE - s.y;
                const int u = int(std::floor((double(s.tip.xx) * dx + double(s.tip.xy) * dy + 1) * l.w / 2));
                const int v = int(std::floor((double(s.tip.yx) * dx + double(s.tip.yy) * dy + 1) * l.h / 2));
                if (u >= 0 && v >= 0 && u < l.w && v < l.h) mean += l.first()[v * l.stride + u] / 32767.0 / (FINE * FINE);
            }
            const double d = mean - double(here[size_t(y * SIDE + x)]);
            squares += d * d, inside += mean > 0 ? 1 : 0;
        }
        CAPTURE(c.wide); CAPTURE(c.high);
        CHECK(std::sqrt(squares / inside) < (picture == sharp ? c.sharp : c.soft));
    }
}

TEST_CASE("a stamp that slowly changes its size or gets flatter never jumps") {
    const Picture tip = plain::picture(512, cloud);
    const Kit kit{Glaze::Uniform, &tip->tip()};
    double worst = 0;
    std::vector<float> last = covered(kit, picture_at(128.2, 127.7, 250, 250, 0.1));
    for (double wide = 249.5; wide > 1; wide *= 0.998) {
        std::vector<float> now = covered(kit, picture_at(128.2, 127.7, wide, wide, 0.1));
        worst = std::max(worst, apart(last, now)), last.swap(now);
    }
    CHECK(worst < 0.008);
    worst = 0, last = covered(kit, picture_at(128.2, 127.7, 120, 120, 0.1));
    for (double high = 119.8; high > 2; high *= 0.998) {
        std::vector<float> now = covered(kit, picture_at(128.2, 127.7, 120, high, 0.1));
        worst = std::max(worst, apart(last, now)), last.swap(now);
    }
    CHECK(worst < 0.008);
}

TEST_CASE("thin and tiny stamps hold as much paint as they are large, wherever they lie between the pixels") {
    const Picture all = plain::picture(64, [](double, double) { return 1; });
    const Kit kit{Glaze::Uniform, &all->tip()};
    struct { double wide, high, off; } cases[] = {{60, 1.8, 0.04}, {60, 0.9, 0.04}, {60, 0.3, 0.04}, {7, 0.5, 0.06}, {4, 4, 0.05},
                                                  {2.5, 2.5, 0.05}, {1, 1, 0.1},     {0.7, 0.7, 0.1}, {0.2, 0.2, 0.1}, {0.5, 0.02, 0.1}};
    for (const auto& c : cases) for (double turns : {0.0, 0.03, 0.125, 0.31}) for (double off = 0; off < 1; off += 0.13) {
        const double held = sum(covered(kit, picture_at(100 + off, 120 + off * 0.7, c.wide, c.high, turns)));
        CAPTURE(c.wide); CAPTURE(c.high); CAPTURE(turns); CAPTURE(off);
        CHECK(std::abs(held / (c.wide * c.high) - 1) < c.off);
    }
}

TEST_CASE("it does not matter how the canvas is cut into tiles") {
    Any any;
    const Picture tip = any.picture(200, 120), grain = any.picture(64, 64);
    const Kit kit{Glaze::Intense, &tip->tip(), &tip->depth(), &grain->grain(), Cut::Height};
    for (int turn = 0; turn < 30; turn++) {
        const Point middle{70'000 + double(any.real(0, 100)), -3'000 + double(any.real(0, 100))};
        Stamp s = picture_at(middle.x, middle.y, any.real(1, 400), any.real(1, 400), any.real(0, 1));
        s.grain = {0.7f, 0.2f, -0.3f, 0.9f}, s.grain_x = any.real(0, 64), s.grain_y = any.real(0, 64), s.depth = 0.6f;
        const int ox = 70'000 - any.whole(0, 200), oy = -3'000 - any.whole(0, 200), right = any.whole(1, 250), down = any.whole(1, 250);
        Gathered here, there;
        lay_stamp(here.planes(true, true), ALL, kit, s, ox, oy);
        lay_stamp(there.planes(true, true), ALL, kit, s, ox + right, oy + down);
        bool same = true;
        for (int y = 0; y < SIDE - down; y++) for (int x = 0; x < SIDE - right; x++) {
            const size_t a = size_t((y + down) * SIDE + x + right), b = size_t(y * SIDE + x);
            same &= here.amount[a] == there.amount[b] && here.rim[a] == there.rim[b];
            for (size_t k = 0; k < 4; k++) same &= here.color[a + k * AREA] == there.color[b + k * AREA];
        }
        CHECK(same);
    }
}

TEST_CASE("only the patch is changed, and there it is the same as without one") {
    Any any;
    const Picture tip = any.picture(90, 90);
    const std::vector<float> parts = any.parts(6 * AREA);
    const Kit kit{Glaze::Uniform, &tip->tip(), &tip->depth()};
    for (int turn = 0; turn < 40; turn++) {
        const int x0 = any.whole(0, 255), y0 = any.whole(0, 255), x1 = any.whole(x0 + 1, 256), y1 = any.whole(y0 + 1, 256);
        Stamp s = picture_at(any.real(0, 256), any.real(0, 256), 200, 150, any.real(0, 1));
        s.round = tip_of(80, 0.4f);
        Kit with = kit;
        if (turn % 2) with.tip = with.depth = nullptr;
        const Gathered before{any.some(parts), any.some(parts, 4 * AREA), any.some(parts)};
        Gathered part = before, all = before;
        lay_stamp(part.planes(true, true), {x0, y0, x1, y1}, with, s, 0, 0);
        lay_stamp(all.planes(true, true), ALL, with, s, 0, 0);
        for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) {
            const size_t i = size_t(y * SIDE + x);
            if (x >= x0 && x < x1 && y >= y0 && y < y1) continue;
            all.amount[i] = before.amount[i], all.rim[i] = before.rim[i];
            for (size_t k = 0; k < 4; k++) all.color[i + k * AREA] = before.color[i + k * AREA];
        }
        CHECK((part == all));
    }
}

TEST_CASE("each glaze adds up stamps in its own way") {
    const Picture all = plain::picture(8, [](double, double) { return 1; });
    auto after = [&](Glaze glaze, int stamps, int halvings = 0) {
        Gathered t;
        Stamp s = picture_at(128, 128, 100, 100);
        s.flow = 0.5f, s.opacity = 0.8f, s.halvings = halvings;
        for (int i = 0; i < stamps; i++) lay_stamp(t.planes(), ALL, {glaze, &all->tip()}, s, 0, 0);
        return double(t.amount[128 * SIDE + 128]);
    };
    for (int stamps : {1, 2, 9}) CHECK(after(Glaze::Light, stamps) == doctest::Approx(0.4));  // only the strongest one counts
    CHECK(after(Glaze::Uniform, 1) == doctest::Approx(0.4));                                  // half of the way to the opacity each time
    CHECK(after(Glaze::Uniform, 2) == doctest::Approx(0.6));
    CHECK(after(Glaze::Uniform, 40) == doctest::Approx(0.8));
    CHECK(after(Glaze::Intense, 1) == doctest::Approx(0.4));  // each covers 0.4 of what was left
    CHECK(after(Glaze::Intense, 2) == doctest::Approx(0.64));
    CHECK(after(Glaze::Intense, 80) == doctest::Approx(1));
    CHECK(after(Glaze::Heavy, 1) == doctest::Approx(0.64));  // each does as much as two
    for (Glaze glaze : {Glaze::Uniform, Glaze::Intense, Glaze::Heavy}) {
        CHECK(after(glaze, 2, 1) == doctest::Approx(after(glaze, 1)));
        CHECK(after(glaze, 4, 2) == doctest::Approx(after(glaze, 1)));
        CHECK(after(glaze, 1, -1) == doctest::Approx(after(glaze, 2)));
        CHECK(after(glaze, 1, -3) == doctest::Approx(after(glaze, 8)));
    }
    CHECK(after(Glaze::UniformBlending, 3) == after(Glaze::Uniform, 3));
    CHECK(after(Glaze::IntenseBlending, 3) == after(Glaze::Intense, 3));
}

TEST_CASE("a later stamp gives its color even where the stroke cannot cover any more") {
    Gathered t;
    Stamp s = round_at(128, 128, tip_of(60, 1));
    const size_t middle = 128 * SIDE + 128;
    auto color = [&](size_t channel) { return t.color[middle + channel * AREA] / t.color[middle + 3 * AREA]; };
    s.ink[0] = 200, s.ink[2] = 40;
    lay_stamp(t.planes(true), ALL, {}, s, 0, 0);
    CHECK(t.amount[middle] == 1);
    CHECK(color(0) == doctest::Approx(200));
    CHECK(color(2) == doctest::Approx(40));
    s.ink[0] = 0, s.ink[2] = 240, s.flow = 0.25f;
    lay_stamp(t.planes(true), ALL, {}, s, 0, 0);
    CHECK(t.amount[middle] == 1);
    CHECK(color(0) == doctest::Approx(150));
    CHECK(color(1) == 0);
    CHECK(color(2) == doctest::Approx(90));
}

TEST_CASE("the rim of a stroke is as deep as the deepest of its stamps") {
    Gathered t;
    for (int i = 0; i < 2; i++) lay_stamp(t.planes(false, true), ALL, {}, round_at(100 + 40.5 * i, 128.5, tip_of(40, 1)), 0, 0);
    auto rim = [&](int x, int y) { return double(t.rim[size_t(y * SIDE + x)]); };
    CHECK(rim(100, 128) == doctest::Approx(1).epsilon(0.03));  // the middle of one stamp, and the rim of the other
    CHECK(rim(140, 128) == doctest::Approx(1).epsilon(0.03));
    CHECK(rim(120, 128) == doctest::Approx(0.5).epsilon(0.05));  // halfway to the rim of both
    CHECK(rim(100, 90) < 0.12);
    CHECK(rim(100, 80) == 0);

    // Beside the stroke there is no rim, and a soft tip has none where its paint is as good as gone.
    for (float hard : {0.0f, 0.3f, 0.7f, 1.0f}) {
        Gathered round, picture;
        const Tip tip = tip_of(70, hard);
        lay_stamp(round.planes(false, true), ALL, {}, round_at(128, 128, tip), 0, 0);
        double strongest = 0;
        for (size_t i = 0; i < size_t(AREA); i++) {
            if (round.amount[i] < 0.02f) strongest = std::max(strongest, double(round.rim[i]));
        }
        CHECK(strongest < 0.05);
        // It must not change when a round tip is flattened a little, and becomes a picture for that.
        const Picture same = round_picture(hard);
        lay_stamp(picture.planes(false, true), ALL, {Glaze::Uniform, &same->tip(), &same->depth()}, flattened_at(128, 128, 70, hard), 0, 0);
        CAPTURE(hard);
        CHECK(apart(round.rim, picture.rim) < 0.06);
    }
}

TEST_CASE("a round tip looks the same as a picture") {
    for (float hard : {0.0f, 0.25f, 0.5f, 0.9f, 1.0f}) for (float radius : {4.0f, 15.0f, 70.0f}) {
        const Picture same = round_picture(hard);
        const std::vector<float> round = covered({}, round_at(128.3, 127.6, tip_of(radius, hard)));
        const std::vector<float> picture = covered({Glaze::Uniform, &same->tip()}, flattened_at(128.3, 127.6, double(radius), hard));
        CAPTURE(hard); CAPTURE(radius);
        // An edge that is only about a pixel wide cannot be quite the same.
        CHECK(apart(round, picture) < 0.3 / std::max(double(radius * (1 - hard)), 1.0));
        CHECK(sum(picture) == doctest::Approx(sum(round)).epsilon(0.3 / double(radius)));
    }
    CHECK(round_picture(0.5f).get() == round_picture(0.502f).get());  // made once for each percent
    CHECK(round_picture(0.5f).get() != round_picture(0.51f).get());
}

TEST_CASE("whoever asks for a round tip at the same time gets the same picture") {
    constexpr size_t THREADS = 4;
    std::vector<std::vector<Picture>> got(THREADS);
    std::latch start(THREADS);
    std::vector<std::thread> threads;
    for (std::vector<Picture>& mine : got)
        threads.emplace_back([&] {
            start.arrive_and_wait();
            for (int percent = 0; percent <= 100; percent++) mine.push_back(round_picture(float(percent) / 100));
        });
    for (std::thread& t : threads) t.join();
    for (const std::vector<Picture>& other : got)
        for (size_t percent = 0; percent <= 100; percent++) CHECK(other[percent].get() == round_picture(float(percent) / 100).get());
}

TEST_CASE("many soft stamps of a picture show no rings") {
    // Beside a formula, which has none: over a few pixels the mean is the same.
    const Picture same = round_picture(0);
    const Tip tip = tip_of(250, 0);
    Gathered round, picture;
    for (int i = -20; i < 20; i++) {
        const double x = 128.4 + i * 25;
        lay_stamp(round.planes(), ALL, {}, round_at(x, -200, tip), 0, 0);
        lay_stamp(picture.planes(), ALL, {Glaze::Uniform, &same->tip()}, flattened_at(x, -200, 250, 0), 0, 0);
    }
    double last = 0;
    for (int y = 0; y < SIDE; y += 4) {
        double more = 0;
        for (size_t i = size_t(y * SIDE); i < size_t((y + 4) * SIDE); i++) more += (double(picture.amount[i]) - double(round.amount[i])) / (4 * SIDE);
        CAPTURE(y);
        if (y > 0) CHECK(std::abs(more - last) < 0.004);  // a level of 8 bits
        last = more;
    }
}

TEST_CASE("what is full already can be left alone, and comes out the same") {
    Any any;
    const Picture tip = any.picture(100, 100);
    for (int turn = 0; turn < 20; turn++) {
        Gathered here;
        const Stamp full = round_at(any.real(0, 256), any.real(0, 256), tip_of(any.real(20, 150), 1));
        lay_stamp(here.planes(true, true), ALL, {}, full, 0, 0);
        Gathered there = here;
        Stamp s = turn % 2 ? picture_at(full.x + 5, full.y - 9, 180, 120, 0.2) : round_at(full.x + 5, full.y - 9, tip_of(90, 0.5f));
        const Kit kit{Glaze::Uniform, turn % 2 ? &tip->tip() : nullptr, turn % 2 ? &tip->depth() : nullptr};
        s.ink[1] = 99;
        const bool more = turn % 4 > 1;  // colors and the rim go on changing in there
        lay_stamp(here.planes(more, more), ALL, kit, s, 0, 0);
        s.done = {full.x, full.y, double(full.round.core) - 0.5};
        lay_stamp(there.planes(more, more), ALL, kit, s, 0, 0);
        CHECK((here == there));
    }
}

TEST_CASE("it makes no difference that a stamp passes over what is full") {
    Any any;
    const Picture tip = any.picture(200, 200), grain = any.picture(256, 256);
    const std::vector<float> parts = any.parts(2 * AREA);
    for (int turn = 0; turn < 60; turn++) {
        Kit kit{GLAZES[turn % 6], turn % 4 > 1 ? &tip->tip() : nullptr, nullptr, turn % 3 ? &grain->grain() : nullptr, Cut(turn % 15)};
        Stamp s = turn % 4 > 1 ? picture_at(any.real(0, 256), any.real(0, 256), 300, any.real(60, 300), any.part())
                               : round_at(any.real(0, 256), any.real(0, 256), tip_of(any.real(40, 200), any.part()));
        s.flow = any.one_in(3) ? 1 : any.real(0.01f, 1), s.opacity = any.one_in(3) ? 1 : any.real(0.01f, 1);
        s.gain = any.one_in(2) ? 1 : any.real(1, 20), s.depth = any.part(), s.grain = {1, 0, 0, 1};
        Gathered here{any.some(parts)};
        // Here and there is as much as the stamp could give, a little less, or more.
        const float most = s.opacity * (kit.glaze == Glaze::Light ? s.flow : 1);
        for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x += 8)
            if (any.one_in(2)) std::fill_n(here.amount.begin() + y * SIDE + x, 8, std::min(most * (1 + float(any.whole(-1, 1)) * 1e-4f), 1.0f));
        Gathered there = here;
        lay_stamp(here.planes(), ALL, kit, s, 0, 0);
        lay_stamp(there.planes(true), ALL, kit, s, 0, 0);  // goes over all of it, for the colors
        CHECK((here.amount == there.amount));
    }
}

TEST_CASE("a stamp says whether it is on the tile") {
    const Picture all = plain::picture(16, [](double, double) { return 1; });
    std::vector<float> amount(AREA);
    auto on = [&](const Kit& kit, const Stamp& s) { return lay_stamp({amount.data()}, ALL, kit, s, 512, 0); };
    CHECK(on({Glaze::Uniform, &all->tip()}, picture_at(500, 100, 40, 40)));
    CHECK_FALSE(on({Glaze::Uniform, &all->tip()}, picture_at(480, 100, 40, 40)));
    CHECK(on({}, round_at(500, 100, tip_of(20, 1))));
    CHECK_FALSE(on({}, round_at(480, 100, tip_of(20, 1))));
    Stamp weak = round_at(600, 100, tip_of(20, 1));
    weak.flow = 0;
    CHECK_FALSE(on({}, weak));
}

TEST_CASE("absurd numbers cover something from nothing to all, and touch nothing else") {
    Any any;
    const Picture tips[] = {any.picture(1, 1), any.picture(3, 200), any.picture(300, 300)};
    auto wild = [&] {
        const float size = std::exp(any.real(-60, 60));
        return any.one_in(5) ? 0.0f : any.one_in(2) ? size : -size;
    };
    for (int turn = 0; turn < 1500; turn++) {
        const Picture& picture = tips[turn % 3];
        Kit kit{GLAZES[any.whole(0, 5)], &picture->tip(), &picture->depth(), &picture->grain(), Cut(any.whole(0, 14)), wild(), wild()};
        if (any.one_in(4)) kit.tip = nullptr;
        if (any.one_in(2)) kit.grain = nullptr;
        // Half of them are at least near the tile.
        const bool near = any.one_in(2);
        const double wide = std::abs(double(wild())) + 1e-20, high = std::abs(double(wild())) + 1e-20;
        Stamp s = picture_at(any.real(-100, 356), any.real(-100, 356), wide, high, any.real(0, 1));
        if (!near) s.x = double(wild()), s.y = double(wild()), s.tip = {wild(), wild(), wild(), wild()};
        s.round = tip_of(std::abs(wild()), any.real(0, 1));
        s.flow = any.part(), s.opacity = any.part(), s.halvings = any.whole(-1000, 1000), s.gain = std::abs(wild()), s.depth = any.part();
        s.grain = {wild(), wild(), wild(), wild()}, s.grain_x = wild(), s.grain_y = wild();
        if (any.one_in(3)) s.done = {double(wild()), double(wild()), double(wild())};
        const int x0 = any.whole(0, 255), y0 = any.whole(0, 255);
        const Patch on{x0, y0, any.whole(x0 + 1, 256), any.whole(y0 + 1, std::min(y0 + 40, 256))};
        Gathered t;
        lay_stamp(t.planes(any.one_in(2), any.one_in(2)), on, kit, s, any.one_in(2) ? 0 : 256.0 * any.whole(-1000, 1000), 0);
        bool fine = true;
        for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) {
            const size_t i = size_t(y * SIDE + x);
            const bool inside = x >= on.x0 && x < on.x1 && y >= on.y0 && y < on.y1;
            fine &= t.amount[i] >= 0 && t.amount[i] <= (inside ? 1 : 0) && t.rim[i] >= 0 && t.rim[i] <= (inside ? 1 : 0);
        }
        CAPTURE(turn);
        CHECK(fine);
    }
}

TEST_CASE("the same stamps leave the same bits, whoever builds the program") {
    // Only + - * and / make these pictures, so they are the same everywhere, too.
    const Picture dome = plain::picture(200, [](double x, double y) { return (1 - x * x - y * y) * (1 + x * y); });
    const Picture weave = plain::picture(64, [](double x, double y) { return 0.5 + x * (1 - x * x) + y * (1 - y * y); });
    auto print = [&](const Kit& kit, double wide, double high, int halvings = 0) {
        Gathered t;
        for (int i = 0; i < 5; i++) {
            const double x = 60.3 + 31.7 * i, y = 100.9 + 13.1 * i;
            Stamp s = kit.tip ? picture_at(x, y, wide, high, 0.07 * i) : round_at(x, y, tip_of(float(wide / 2), 0.3f));
            s.flow = 0.6f, s.opacity = 0.9f, s.halvings = halvings, s.gain = 1.3f, s.depth = 0.8f;
            s.ink[0] = float(40 * i), s.ink[1] = 77, s.ink[2] = 255;
            s.grain = {0.8f, 0.3f, -0.3f, 0.8f}, s.grain_x = 11.5f, s.grain_y = float(i);
            lay_stamp(t.planes(true, true), ALL, kit, s, 0, 0);
        }
        return plain::hash_of(t.amount) ^ 3 * plain::hash_of(t.color) ^ 5 * plain::hash_of(t.rim);
    };
    const Copies *tip = &dome->tip(), *depth = &dome->depth(), *grain = &weave->grain();
    CHECK(print({}, 90, 90) == 18059530009496937670u);
    CHECK(print({}, 1.7, 1.7) == 8280202885763281708u);
    CHECK(print({Glaze::Light, tip, depth}, 120, 120) == 14007048376846708073u);
    CHECK(print({Glaze::Uniform, tip, depth}, 90, 11, 2) == 5736726756265671634u);
    CHECK(print({Glaze::Intense, tip, depth}, 3, 3, -1) == 11204860297948588711u);
    CHECK(print({Glaze::Heavy, tip, depth, grain}, 170, 100) == 7608432109038131167u);
    const uint64_t cuts[] = {8402184037440342000u, 14743482884360868771u, 16493812070282744976u, 13495337465346944406u,
                             11470987679813721294u, 2589930506983596378u, 9524215184847862512u, 16728022648006608288u,
                             16466867949369701022u, 3011665246953047963u, 12038859528725883512u, 17283576630117604777u,
                             6635001143267073170u, 4058393102666897334u, 2495766119886138319u};
    for (int cut = 0; cut < 15; cut++) {
        CAPTURE(cut);
        CHECK(print({Glaze::Uniform, cut % 2 ? tip : nullptr, depth, grain, Cut(cut), 1.4f, -0.1f}, 80, 80) == cuts[cut]);
    }
}
