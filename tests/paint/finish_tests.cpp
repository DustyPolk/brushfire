// How a tile is painted from what a stroke has gathered on it.
#include "doctest.h"
#include "paint/finish.hpp"
#include "paint/pixels.hpp"
#include "paint/turns.hpp"
#include "plain.hpp"

using namespace paint;
using plain::Any;

namespace {

constexpr int TONES = int(Tone::Luminosity) + 1, CUTS = int(Cut::Normal) + 1;

uint32_t any_pixel(Any& any) {
    const int a = int(any.part() * 255);
    return whole(any.part() * float(a), any.part() * float(a), any.part() * float(a), float(a));
}
uint32_t any_paint(Any& any) { return whole(any.part() * 255, any.part() * 255, any.part() * 255, 255); }
Pixels any_pixels(Any& any, int n = AREA) {
    Pixels out(size_t(n), 0);
    for (uint32_t& p : out) p = any_pixel(any);
    return out;
}
Patch any_patch(Any& any) {
    const int x0 = any.whole(0, 255), y0 = any.whole(0, 255);
    return {x0, y0, any.whole(x0 + 1, 256), any.whole(y0 + 1, 256)};
}
// Colors as stamps leave them: times how much of them there is.
std::vector<float> any_colors(Any& any, const std::vector<float>& parts) {
    std::vector<float> out = any.some(parts, 4 * AREA);
    for (size_t i = 0; i < 3 * size_t(AREA); i++) out[i] *= out[i % AREA + 3 * AREA] * 255;
    return out;
}

// A tile whose stroke covers the same everywhere, over one color.
struct Even {
    std::vector<float> amount = std::vector<float>(AREA, 1.0f), rim = std::vector<float>(AREA);
    Pixels before = Pixels(AREA, 0xffffffffu), out = Pixels(AREA);
    uint32_t painted(const Finish& how, int at = 0) {
        finish(out.data(), before, {amount.data(), nullptr, rim.data()}, nullptr, ALL, how);
        return out[size_t(at)];
    }
};

}  // namespace

TEST_CASE("a tile with nothing but amounts is painted as `blend` does it, bit for bit") {
    Any any;
    const std::vector<float> paper = any.parts(), parts = any.parts(2 * AREA);
    const Pixels pixels = any_pixels(any, 2 * AREA);
    for (int turn = 0; turn < 200; turn++) {
        std::vector<float> amount = any.some(parts);
        const Pixels before = any.one_in(4) ? Pixels() : any.some(pixels), beside = any.some(pixels);
        const Noise noise{uint32_t(any.whole(0, 1 << 30)), uint32_t(any.whole(0, 1 << 30)), uint32_t(turn)};
        const Patch on = any.one_in(2) ? ALL : any_patch(any);
        Finish how;
        how.paint = any.one_in(3) ? 0 : any_paint(any), how.opacity = any.one_in(3) ? 1 : any.real(0, 1), how.keeps = any.one_in(3);
        if (any.one_in(3)) how.paper = {paper.data(), any.real(0.3f, 2)};
        if (any.one_in(2)) how.noise = &noise;
        const uint32_t* const area = any.one_in(3) ? beside.data() : nullptr;
        Pixels here(AREA, 0x12345678u), there = here;
        finish(here.data(), before, {amount.data()}, nullptr, on, how, area);
        blend(there.data(), before, amount.data(), on, how.paint, how.opacity, how.keeps, how.paper, how.noise, area);
        CAPTURE(turn);
        CHECK((here == there));
    }
}

TEST_CASE("each pixel becomes what the formulas say, whatever is turned on") {
    Any any;
    const Picture weave = any.picture(256, 256);
    const Copies& grain = weave->grain();
    const std::vector<float> paper = any.parts(), parts = any.parts(6 * AREA);
    const Pixels pixels = any_pixels(any, 2 * AREA);
    for (int turn = 0; turn < 8 * TONES; turn++) {
        std::vector<float> amount = any.some(parts), rim = any.some(parts), color = any_colors(any, parts), second = any.some(parts);
        const Pixels before = any.one_in(8) ? Pixels() : any.some(pixels), beside = any.some(pixels);
        const bool colors = any.one_in(3), seconds = any.one_in(3), grainy = any.one_in(3), rough = any.one_in(3), held = any.one_in(3);
        const int u = any.whole(0, 255), v = any.whole(0, 255);
        Finish how;
        how.tone = Tone(turn % TONES), how.burnt_tone = Tone(any.whole(0, TONES - 1));
        how.paint = any.one_in(9) ? 0 : any_paint(any), how.opacity = any.one_in(2) ? 1 : any.real(0, 1), how.keeps = any.one_in(3);
        how.wet = any.one_in(2) ? 0 : any.real(0, 1), how.burnt = any.one_in(2) ? 0 : any.real(0, 1);
        how.second = Cut(any.whole(0, CUTS - 1)), how.cut = Cut(any.whole(0, CUTS - 1));
        // Each pixel sees one texel of the grain.
        if (grainy) how.grain = &grain, how.lies = {1, 0, 0, 1}, how.grain_x = u, how.grain_y = v;
        how.depth = any.part(), how.light = any.part(), how.grain_gain = any.real(-2, 2), how.grain_lift = any.real(-1, 1);
        if (rough) how.paper = {paper.data(), any.real(0.3f, 2)};
        how.level = any.one_in(2) ? 0 : any.real(0, 0.99f), how.sharp = any.real(0, 20);
        const Patch on = any.one_in(2) ? ALL : any_patch(any);
        Pixels out(AREA, 0x12345678u);
        finish(out.data(), before, {amount.data(), colors ? color.data() : nullptr, rim.data()}, seconds ? second.data() : nullptr, on, how,
               held ? beside.data() : nullptr);

        int wrong = 0;
        bool beyond = false;
        for (int y = turn % 3; y < SIDE; y += 3) for (int x = 0; x < SIDE; x++) {
            const size_t i = size_t(y * SIDE + x);
            if (x < (on.x0 & ~7) || x >= ((on.x1 + 7) & ~7) || y < on.y0 || y >= on.y1) {
                beyond |= out[i] != 0x12345678u;
                continue;
            }
            plain::Gathered gathered{double(amount[i]), {}, double(rim[i])};
            for (size_t k = 0; k < 4; k++) gathered.color[k] = double(color[i + k * AREA]);
            const double other = double(second[i]), area = double(channel(beside[i], 24)) / 255, hills = double(paper[i]);
            const double m = grain.levels[0].first()[((y + v) & 255) * grain.levels[0].stride + ((x + u) & 255)] / 32767.0;
            const uint32_t want = plain::finish(before.empty() ? 0 : before[i], gathered, colors, seconds ? &other : nullptr, grainy ? &m : nullptr,
                                                rough ? &hills : nullptr, how, held ? &area : nullptr);
            wrong += apart(want, out[i]) > 1;
        }
        CAPTURE(turn); CAPTURE(int(how.tone)); CAPTURE(int(how.burnt_tone)); CAPTURE(int(how.second)); CAPTURE(int(how.cut));
        // Some formulas jump from one value to another, and the last digit of a number decides on which side a pixel is.
        CHECK(wrong < 5);
        CHECK_FALSE(beyond);
    }
}

TEST_CASE("no tone makes a color stronger than its alpha, and a locked layer keeps that") {
    Any any;
    const std::vector<float> parts = any.parts(2 * AREA);
    const Pixels pixels = any_pixels(any, 2 * AREA);
    for (int turn = 0; turn < 2 * TONES; turn++) {
        std::vector<float> amount = any.some(parts);
        const Pixels before = any.some(pixels);
        const Noise noise{0, 0, uint32_t(turn)};
        Finish how;
        how.tone = Tone(turn % TONES), how.paint = any_paint(any), how.noise = &noise, how.keeps = turn < TONES;
        Pixels out(AREA);
        finish(out.data(), before, {amount.data()}, nullptr, ALL, how);
        bool fits = true, kept = true;
        for (size_t i = 0; i < size_t(AREA); i++) {
            const uint32_t a = out[i] >> 24;
            fits &= (out[i] & 255) <= a && (out[i] >> 8 & 255) <= a && (out[i] >> 16 & 255) <= a;
            kept &= a == before[i] >> 24;
        }
        CAPTURE(int(how.tone));
        CHECK(fits);
        CHECK(kept == how.keeps);
    }
}

TEST_CASE("where the layer is empty, every tone leaves the paint as it is") {
    Any any;
    std::vector<float> amount = any.parts();
    const Noise noise{3, 4, 5};
    for (int tone = 0; tone < TONES; tone++) for (const Pixels& before : {Pixels(), Pixels(AREA)}) {
        Finish how;
        how.tone = Tone(tone), how.paint = 0xff3080c0u, how.noise = &noise;
        Pixels here(AREA), there(AREA);
        finish(here.data(), before, {amount.data()}, nullptr, ALL, how);
        blend(there.data(), {}, amount.data(), ALL, how.paint, 1, false, {}, &noise);
        CAPTURE(tone);
        CHECK((here == there));
    }
}

TEST_CASE("rubbing out is the same with every tone") {
    Any any;
    std::vector<float> amount = any.parts(), rim = any.parts();
    const Pixels before = any_pixels(any);
    for (int tone = 0; tone < TONES; tone++) {
        Finish how;
        how.tone = how.burnt_tone = Tone(tone), how.burnt = 1;
        Pixels here(AREA), there(AREA);
        finish(here.data(), before, {amount.data(), nullptr, rim.data()}, nullptr, ALL, how);
        blend(there.data(), before, amount.data(), ALL, 0, 1, false);
        CAPTURE(tone);
        CHECK((here == there));
    }
}

TEST_CASE("wet edges clear the rim of a stroke, and the more the wider it is") {
    Even tile;
    for (size_t i = 0; i < size_t(AREA); i++) tile.rim[i] = float(i % SIDE) / 255;  // the rim is on the left
    Finish how;
    how.paint = 0xff000000u;
    auto brightness = [&](int x) { return int(tile.painted(how, x) & 255); };
    CHECK(brightness(0) == 0);  // without wet edges a stroke is as strong at its rim as anywhere
    int wide = 0;
    for (float wet : {0.1f, 0.4f, 0.7f, 1.0f}) {
        how.wet = wet;
        CHECK(brightness(0) == 255);
        CHECK(brightness(255) == 0);
        int clear = 0;
        for (int x = 1; x < SIDE; x++) CHECK(brightness(x) <= brightness(x - 1));
        while (brightness(clear) > 0) clear++;
        CHECK(clear > wide);
        wide = clear;
    }
}

TEST_CASE("burnt edges darken the rim of a stroke, and nothing else") {
    Even tile;
    std::fill(tile.amount.begin(), tile.amount.end(), 0.5f);
    std::fill(tile.before.begin(), tile.before.end(), 0u);
    for (size_t i = 0; i < size_t(AREA); i++) tile.rim[i] = float(i % SIDE) / 255;
    Finish how;
    how.paint = 0xff80c0ffu, how.burnt = 1;
    const uint32_t rim = tile.painted(how, 0), inside = tile.painted(how, 200);
    CHECK(inside == 0x80406080u);
    CHECK(rim == 0x80204880u);  // each channel times itself
    how.burnt_tone = Tone::Screen;
    CHECK((tile.painted(how, 0) >> 8 & 255) > (inside >> 8 & 255));
}

TEST_CASE("a threshold leaves bare what is bare and full what is full, however soft it is") {
    Even tile;
    Finish how;
    how.paint = 0xff000000u;
    for (float level : {0.001f, 0.1f, 0.5f, 0.9f, 1.0f}) for (float sharp : {0.0f, 1.0f, 200.0f}) {
        how.level = level, how.sharp = sharp;
        for (int i = 0; i < 8; i++) tile.amount[size_t(i)] = float(i) / 7;
        CAPTURE(level); CAPTURE(sharp);
        CHECK(tile.painted(how, 0) == 0xffffffffu);
        CHECK(tile.painted(how, 7) == 0xff000000u);
    }
    // One that is steep is a cut: more than the level is all, and less is nothing.
    how.level = 0.5f, how.sharp = 1000;
    CHECK(tile.painted(how, 3) == 0xffffffffu);
    CHECK(tile.painted(how, 4) == 0xff000000u);
}

TEST_CASE("a grain that lies still goes on from one tile to the next") {
    Any any;
    const Picture weave = plain::picture(100, [](double x, double y) { return 0.5 + 0.5 * std::sin(x * 9) * std::cos(y * 7 + x * 3); });
    std::vector<float> amount(AREA, 1.0f);
    for (int turn = 0; turn < 20; turn++) {
        const Point way = heading(double(any.real(0, 1)));
        const double scale = std::exp(double(any.real(-3, 2)));
        const Turned lies{float(way.x * scale), float(-way.y * scale), float(way.y * scale), float(way.x * scale)};
        Finish how;
        how.paint = 0xff000000u, how.grain = &weave->grain(), how.lies = lies;
        how.grain_x = double(any.real(-1000, 1000)), how.grain_y = double(any.real(-1000, 1000));
        Pixels here(AREA), there(AREA);
        finish(here.data(), {}, {amount.data()}, nullptr, ALL, how);
        const plain::Seen seen(weave->grain(), true, lies, 1, {how.grain_x, how.grain_y});
        const int right = any.whole(1, 255), down = any.whole(1, 255);  // another tile begins there
        how.grain_x += double(lies.xx) * right + double(lies.xy) * down, how.grain_y += double(lies.yx) * right + double(lies.yy) * down;
        finish(there.data(), {}, {amount.data()}, nullptr, ALL, how);
        uint32_t seam = 0, off = 0;
        for (int y = down; y < SIDE; y++) for (int x = right; x < SIDE; x++) {
            const uint32_t pixel = here[size_t(y * SIDE + x)];
            seam = std::max(seam, apart(pixel, there[size_t((y - down) * SIDE + x - right)]));
            off = std::max(off, apart(pixel, uint32_t(seen.at(x + 0.5, y + 0.5) * 255 + 0.5) << 24));
        }
        CAPTURE(scale);
        CHECK(seam <= 1);
        CHECK(off <= 1);
    }
}

TEST_CASE("the same tile is painted with the same bits, whoever builds the program") {
    // Only + - and * make these numbers, so they are the same everywhere, too.
    std::vector<float> amount(AREA), rim(AREA), second(AREA), color(4 * AREA);
    Pixels before(AREA);
    for (uint32_t i = 0; i < uint32_t(AREA); i++) {
        const uint32_t x = i % SIDE, y = i / SIDE, a = (x * 7 + y * 3) & 255;
        amount[i] = float((x * x + y * 5) & 1023) / 1023.0f, rim[i] = float(x) / 255.0f, second[i] = float((x * 11 + y * y) & 255) / 255.0f;
        for (uint32_t k = 0; k < 3; k++) color[i + k * AREA] = float((x * (k + 1) + y * 2) & 255) * 0.75f;
        color[i + 3 * AREA] = 0.75f;
        before[i] = whole(float(a * (y & 255) / 255), float(a * (x & 255) / 255), float(a * ((x + y) & 255) / 255), float(a));
    }
    const Picture weave = plain::picture(64, [](double x, double y) { return 0.5 + x * (1 - x * x) + y * (1 - y * y); });
    const Noise noise{512, 256, 9};
    Finish how;
    how.paint = 0xff3060c0u, how.opacity = 0.9f, how.noise = &noise, how.wet = 0.5f, how.burnt = 0.8f, how.second = Cut::Height;
    how.grain = &weave->grain(), how.lies = {0.6f, 0.2f, -0.2f, 0.6f}, how.grain_x = 3.25, how.depth = 0.7f, how.level = 0.1f, how.sharp = 3;
    const uint64_t prints[TONES] = {7279970647052992988u, 8197750017611483069u, 134956977555726604u, 14050150956019611124u,
                                    12532289036527489361u, 17760889263811774798u, 17585546280384946265u, 9815268749790885124u,
                                    16752613400425799967u, 7271921091084913572u, 5218192867483784418u, 16458337342110842821u,
                                    16776676990837945553u, 6656507632323552830u, 4518611884703535753u, 1360381114538044145u,
                                    14870182658157381288u, 14628818993308339642u, 5062787040930747923u, 7342157270649177396u,
                                    8506375893058164611u, 8475391243730732836u, 12956221205267758722u, 17433541072752409614u,
                                    3975299945898694093u, 5575941035754928775u};
    for (int tone = 0; tone < TONES; tone++) {
        how.tone = Tone(tone);
        Pixels out(AREA);
        finish(out.data(), before, {amount.data(), tone % 3 ? nullptr : color.data(), rim.data()}, second.data(), ALL, how);
        CAPTURE(tone);
        CHECK(plain::hash_of(out) == prints[tone]);
    }
}
