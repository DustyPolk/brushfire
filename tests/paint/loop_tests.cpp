// The loops that go eight pixels at a time do exactly what the plain loops in port.hpp do, one pixel after the other.
#include <random>

#include "doctest.h"
#include "paint/layer.hpp"
#include "paint/smear.hpp"
#include "port.hpp"

using namespace paint;

namespace {

struct Any {
    std::mt19937 bits{7};
    float real(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(bits); }
    int whole(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(bits); }
    // Premultiplied, with a good part of empty and solid ones.
    Pixels tile() {
        Pixels out(AREA);
        for (uint32_t& p : out) {
            int kind = whole(0, 3);
            uint32_t a = kind == 0 ? 0 : kind == 1 ? 255 : uint32_t(whole(1, 254));
            p = a << 24;
            for (int s : {0, 8, 16}) p |= uint32_t(whole(0, int(a))) << s;
        }
        return out;
    }
    std::vector<float> amounts() {
        std::vector<float> out(AREA);
        for (float& v : out) v = whole(0, 2) == 0 ? 0 : real(0, 1);
        return out;
    }
    Patch patch() {
        int x0 = whole(0, 255), y0 = whole(0, 255);
        return {x0, y0, whole(x0 + 1, 256), whole(y0 + 1, 256)};
    }
    Dab dab(float radius) {
        const float flow = whole(0, 2) == 0 ? 1.0f : real(0, 1), opacity = whole(0, 2) == 0 ? 1.0f : real(0, 1);
        const Tip tip = whole(0, 9) == 0 ? PIXEL : tip_of(real(0.1f, radius), whole(0, 2) == 0 ? 1.0f : real(0, 1));
        return {real(-100, 356), real(-100, 356), tip, flow, opacity, whole(0, 1) * whole(1, 5)};
    }
};

}  // namespace

TEST_CASE("eight pixels at a time are the same as one after the other") {
    Any any;
    const auto grain = any.amounts();
    for (int turn = 0; turn < 60; turn++) {
        const Patch on = any.patch();
        const Dab dab = any.dab(turn % 4 == 1 ? 3 : turn % 2 ? 20 : 250);
        auto here = any.amounts(), there = here;
        // `done` may only name what is full already, so a full dab goes first.
        const Dab full{dab.x - any.real(-20, 20), dab.y - any.real(-20, 20), tip_of(dab.tip.extent, 1), 1, 1};
        CHECK(lay_dab(here.data(), on, full, {}) == port::lay_dab(there.data(), on, full, {}));
        const Disc done = turn % 3 ? Disc{full.x, full.y, full.tip.core - 0.5f} : Disc{};
        CHECK(lay_dab(here.data(), on, dab, done) == port::lay_dab(there.data(), on, dab, done));
        CHECK((here == there));

        const Pixels before = turn % 6 ? any.tile() : Pixels{};
        Pixels a = any.tile(), b = a;
        const uint32_t paint = turn % 4 ? any.bits() | 0xff000000u : 0;
        const bool keeps = turn % 2;
        const float opacity = any.real(0, 1);
        const Paper paper = turn % 5 ? Paper{} : Paper{grain.data(), 0.8f};
        const Noise noise{uint32_t(any.bits()), uint32_t(any.bits()), uint32_t(any.bits())};
        const Noise* rounds = turn % 3 ? &noise : nullptr;
        blend(a.data(), before, here.data(), on, paint, opacity, keeps, paper, rounds);
        port::blend(b.data(), before, here.data(), on, paint, opacity, keeps, paper, rounds);
        CHECK((a == b));

        std::vector<float> fine(4 * AREA, 0), fine2(4 * AREA, 0);
        refine(fine.data(), before, ALL);
        port::refine(fine2.data(), before, ALL);
        CHECK((fine == fine2));
        Finger finger = finger_of(tip_of(any.real(1, 60), any.real(0, 1)));
        for (float& v : finger.carried) v = any.real(0, 255);
        Finger finger2 = finger;
        // Many dabs at once, up and down, come to the same as one after the other.
        std::vector<Rub> rubs;
        int64_t cx = any.whole(-60, 250), cy = any.whole(-60, 250);
        for (int i = 0; i < 12; i++) {
            const float strength = any.real(0, 1);
            const bool first = i == 0 && turn % 7 == 0;
            rubs.push_back({fine.data(), on, 0, 0, cx, cy, strength, first});
            port::smear(fine2.data(), finger2, on, cx, cy, strength, first);
            cx += any.whole(-9, 9);
            cy += turn % 2 ? any.whole(0, 40) : any.whole(-20, 20);
        }
        smear(finger, rubs);
        CHECK((fine == fine2));
        CHECK((finger.carried == finger2.carried));
        coarsen(a.data(), fine.data(), before, on, keeps);
        port::coarsen(b.data(), fine2.data(), before, on, keeps);
        CHECK((a == b));

        const Pixels top = any.tile();
        const Mix mix = turn % 2 ? Mix::Multiply : Mix::Normal;
        lay(a.data(), top.data(), opacity, mix);
        for (size_t i = 0; i < b.size(); i++) b[i] = over(b[i], top[i], opacity, mix == Mix::Multiply);
        CHECK((a == b));
        fade(a.data(), opacity);
        for (uint32_t& v : b) v = whole(channel(v, 0) * opacity, channel(v, 8) * opacity, channel(v, 16) * opacity, channel(v, 24) * opacity);
        CHECK((a == b));
    }
}
