// The tiles, their smaller copies, and what one pixel does to another.
#include <random>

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

TEST_CASE("the smaller copies are the same if only a part of each tile is told to have changed") {
    std::mt19937 bits(3);
    auto whole = [&](int from, int to) { return from + int(bits() % uint32_t(to - from + 1)); };
    Sheet parts, all;
    for (int turn = 0; turn < 300; turn++) {
        const Key key{whole(-3, 2), whole(-3, 2)};
        if (turn % 9 == 8) parts.exchange(key, {}), all.exchange(key, {});
        else {
            const int x = whole(0, 255), y = whole(0, 255);
            const Patch on{x, y, whole(x + 1, 256), whole(y + 1, 256)};
            const uint32_t color = bits();
            auto paint = [&](uint32_t* px) { for (int v = on.y0; v < on.y1; v++) std::fill(px + v * SIDE + on.x0, px + v * SIDE + on.x1, color); };
            paint(parts.open(key)), parts.mark(key, on);
            all.edit(key, paint);
        }
        if (turn % 4) continue;
        const int level = whole(1, LEVELS - 1);
        for (int ty = -2; ty < 2; ty++) for (int tx = -2; tx < 2; tx++) {
            parts.refresh(level, {tx, ty}), all.refresh(level, {tx, ty});
            const Tile *const a = parts.tile(level, {tx, ty}), *const b = all.tile(level, {tx, ty});
            REQUIRE(!a == !b);
            if (a) CHECK((a->pixels == b->pixels));
        }
    }
}

TEST_CASE("a tile tells where it is not as it was, for whoever has a copy of it") {
    Sheet sheet;
    const Key key{1, 1};
    auto rev = [&] { return sheet.tile(0, key)->rev; };
    auto since = [&](uint64_t earlier) { return sheet.tile(0, key)->since(earlier); };
    auto change = [&](Patch on) { sheet.open(key), sheet.mark(key, on); };
    change({10, 10, 20, 20});
    const uint64_t first = rev();
    CHECK(since(0) == ALL);  // there is no copy yet
    CHECK(since(first) == NOTHING);
    change({30, 40, 50, 60});
    CHECK(since(first) == Patch{30, 40, 50, 60});
    change({0, 50, 5, 70});
    CHECK(since(first) == Patch{0, 40, 50, 70});
    change(NOTHING);
    CHECK(since(rev()) == NOTHING);
    // After many changes nobody knows any more, nor if another tile came in between.
    for (int i = 0; i < 4; i++) change({1, 1, 2, 2});
    CHECK(since(first) == ALL);
    const uint64_t last = rev();
    sheet.exchange(key, {});
    change({1, 1, 2, 2});
    CHECK(since(last) == ALL);
    // The smaller copies do the same.
    sheet.refresh(1, {0, 0});
    const uint64_t small = sheet.tile(1, {0, 0})->rev;
    change({2, 2, 5, 5});
    sheet.refresh(1, {0, 0});
    CHECK(sheet.tile(1, {0, 0})->since(small) == Patch{129, 129, 131, 131});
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
