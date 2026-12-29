// The tiles, their smaller copies, and what one pixel does to another.
#include "doctest.h"
#include "paint/numbers.hpp"
#include "paint/pixels.hpp"
#include "paint/sheet.hpp"

using namespace paint;

TEST_CASE("a smaller copy holds the mean of four pixels") {
    Sheet sheet;
    sheet.edit({-1, -1}, [](uint32_t* px) {
        px[0] = 0xff0000ff;
        px[1] = 0xff00ff00;
        px[256] = 0x80800000;
    });
    sheet.refresh(1, {-1, -1});
    const Tile* t = sheet.tile(1, {-1, -1});
    REQUIRE(t);
    // The tile (-1, -1) is the bottom right quarter of the one that shows it.
    CHECK(t->pixels[128 * 256 + 128] == 0xa0204040);
}

TEST_CASE("tiles can be exchanged, and every change gets a new number") {
    Sheet sheet;
    sheet.edit({2, 3}, [](uint32_t* px) { px[5] = 7; });
    uint64_t rev = sheet.tile(0, {2, 3})->rev;
    CHECK(sheet.pixel(2 * 256 + 5, 3 * 256) == 7);
    CHECK(sheet.pixel(-1, -1) == 0);
    CHECK(sheet.bounds() == Area{517, 768, 518, 769});
    for (int level = 1; level < LEVELS; level++) sheet.refresh(level, {2 >> level, 3 >> level});
    CHECK(sheet.weight() == 6);
    Pixels were = sheet.exchange({2, 3}, Pixels(AREA, 9));
    CHECK(were[5] == 7);
    CHECK(sheet.tile(0, {2, 3})->rev > rev);
    were = sheet.exchange({2, 3}, {});
    CHECK(were == Pixels(AREA, 9));
    CHECK(sheet.count() == 0);
    CHECK(!sheet.bounds());
    // The smaller copies hear of it only when they are looked at.
    CHECK(sheet.weight() == 5);
    sheet.refresh(5, {0, 0});
    CHECK(sheet.weight() == 0);
}

TEST_CASE("the reference numbers of pixels (24.1)") {
    CHECK(over(0x80402010, 0x40100804, 1, false) == 2688557072u);
    CHECK(over(0x80402010, 0x40100804, 0.5f, false) == 2420121616u);
    CHECK(over(0x80402010, 0x40100804, 1, true) == 2688294158u);
    CHECK(over(0xffffffff, 0xff2040ff, 0.5f, true) == 4287668479u);
    CHECK(on_paper(0x80402010) == 4290748303u);
    CHECK(straight(0x80402010) == 2155888672u);
    CHECK(on_paper(0) == 4294967295u);
}

TEST_CASE("numbers that do not fit become the nearest that does") {
    CHECK(whole_number<uint32_t>(-1.5) == 0);
    CHECK(whole_number<uint32_t>(2.9) == 2);
    CHECK(whole_number<uint32_t>(1e20) == 0xffffffffu);
    CHECK(whole_number<int64_t>(-2.9) == -2);
    CHECK(whole_number<int64_t>(1e300) == INT64_MAX);
    CHECK(whole_number<int64_t>(-1e300) == INT64_MIN);
    CHECK(whole_number<int32_t>(std::nan("")) == 0);
    CHECK(clamp(5, 0, 3) == 3);
    CHECK(smoothstep(0, 2, 1) == 0.5);
}
