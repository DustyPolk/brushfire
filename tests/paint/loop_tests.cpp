// The loops that go eight pixels at a time do exactly what the specification's loops do, one pixel after the other.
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
    Spot spot(float radius) { return {real(-100, 356), real(-100, 356), real(0.35f, radius), real(0, 1)}; }
};

}  // namespace

TEST_CASE("eight pixels at a time are the same as one after the other") {
    Any any;
    const auto grain = any.amounts();
    for (int turn = 0; turn < 60; turn++) {
        const Patch on = any.patch();
        const Spot p = any.spot(turn % 2 ? 20 : 250), q = turn % 5 ? any.spot(250) : p;
        auto here = any.amounts(), there = here;
        const float soft = turn % 3 ? 0 : 0.7f;
        const float* paper = turn % 4 ? nullptr : grain.data();
        CHECK(cover_line(here.data(), on, p, q, soft, paper) == port::cover_line(there.data(), on, p, q, soft, paper));
        CHECK((here == there));
        CHECK(cover_puff(here.data(), on, p) == port::cover_puff(there.data(), on, p));
        CHECK((here == there));

        const Pixels before = turn % 6 ? any.tile() : Pixels{};
        Pixels a = any.tile(), b = a;
        const uint32_t paint = turn % 4 ? any.bits() | 0xff000000u : 0;
        const bool keeps = turn % 2;
        const float opacity = any.real(0, 1);
        blend(a.data(), before, here.data(), on, paint, opacity, keeps);
        port::blend(b.data(), before, here.data(), on, paint, opacity, keeps);
        CHECK((a == b));

        // The brush carries as much as it is wide, so only pixels under it are asked for.
        std::vector<float> fine(4 * AREA, 0), fine2(4 * AREA, 0);
        const Spot dab{any.real(0, 256), any.real(0, 256), any.real(1, 60), 1};
        const int64_t side = int64_t(std::ceil(dab.radius * 2)) + 4;
        const int64_t cx = std::llround(dab.x - float(side) / 2), cy = std::llround(dab.y - float(side) / 2);
        const int64_t reach = int64_t(dab.radius) + 2;
        const Patch under{int(std::max<int64_t>(int64_t(dab.x) - reach, 0)), int(std::max<int64_t>(int64_t(dab.y) - reach, 0)),
                          int(std::min<int64_t>(int64_t(dab.x) + reach, 256)), int(std::min<int64_t>(int64_t(dab.y) + reach, 256))};
        refine(fine.data(), before, ALL);
        port::refine(fine2.data(), before, ALL);
        CHECK((fine == fine2));
        std::vector<float> carried(size_t(4 * side * side));
        for (float& v : carried) v = any.real(0, 255);
        auto carried2 = carried;
        const float keep = any.real(0, 1), much = any.real(0, 1);
        smear(fine.data(), carried.data(), under, cx, cy, side, dab, keep, much);
        port::smear(fine2.data(), carried2.data(), under, cx, cy, side, dab, keep, much);
        CHECK((fine == fine2));
        CHECK((carried == carried2));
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
