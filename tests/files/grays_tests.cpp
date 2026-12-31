#include "doctest.h"
#include "files/brushes.hpp"

#include <algorithm>
#include <array>
#include <random>

using namespace files;

TEST_CASE("a picture that is too big for a brush gets smaller and looks the same") {
    // Dark on the left and bright on the right, 3 by 2 times too big.
    const size_t w = 3000, h = 1000;
    std::vector<uint8_t> px(w * h);
    for (size_t y = 0; y < h; y++) for (size_t x = 0; x < w; x++) px[y * w + x] = uint8_t(x * 255 / (w - 1));
    const paint::Picture p = picture_of(w, h, std::move(px), "Slope");
    CHECK(p->name() == "Slope");
    CHECK(p->w() == paint::Gray::MOST);
    CHECK(p->h() == 682);
    for (int x : {0, 512, 1024, 1536, 2047}) CHECK(std::abs(int(p->pixels()[size_t(300 * p->w() + x)]) - x * 255 / 2047) <= 1);
}

TEST_CASE("a picture without pixels is refused") {
    CHECK_THROWS_AS(picture_of(0, 4, {}, ""), BadFile);
    CHECK_THROWS_AS(picture_of(4, 4, std::vector<uint8_t>(15), ""), BadFile);
}

namespace {

// A picture that is `paper` all over but for a box of `ink`. Both are red, green, blue and alpha.
using Color = std::array<uint8_t, 4>;
Image boxed(uint32_t w, uint32_t h, Color paper, Color ink, uint32_t left, uint32_t top, uint32_t right, uint32_t bottom) {
    Image out{w, h, {}};
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++) {
            const Color& c = x >= left && x < right && y >= top && y < bottom ? ink : paper;
            out.pixels.insert(out.pixels.end(), c.begin(), c.end());
        }
    return out;
}

// A box of full paint, 20 by 6, with one empty pixel around it.
void check_is_box(const paint::Picture& p) {
    REQUIRE(p->w() == 22);
    REQUIRE(p->h() == 8);
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 22; x++) CHECK(int(p->pixels()[size_t(y * 22 + x)]) == (x > 0 && x < 21 && y > 0 && y < 7 ? 255 : 0));
}

constexpr Color WHITE{255, 255, 255, 255}, BLACK{0, 0, 0, 255}, NOTHING{0, 0, 0, 0};

}  // namespace

TEST_CASE("a tip is what is dark on white, what is white on black, or what can be seen of a drawing, cut to its shape") {
    check_is_box(tip_from(boxed(100, 80, WHITE, BLACK, 30, 40, 50, 46), "Dark on white"));
    check_is_box(tip_from(boxed(100, 80, BLACK, WHITE, 30, 40, 50, 46), "White on black"));
    check_is_box(tip_from(boxed(100, 80, NOTHING, BLACK, 30, 40, 50, 46), "Black on nothing"));
    check_is_box(tip_from(boxed(100, 80, NOTHING, WHITE, 30, 40, 50, 46), "White on nothing"));
    CHECK(tip_from(boxed(100, 80, WHITE, BLACK, 30, 40, 50, 46), "Blot")->name() == "Blot");
}

TEST_CASE("a shape that reaches the sides of its picture keeps its margin and its shape") {
    check_is_box(tip_from(boxed(20, 30, WHITE, BLACK, 0, 0, 20, 6), "At the top"));
}

TEST_CASE("gray paint on a clean ground keeps its strength") {
    const paint::Picture p = tip_from(boxed(40, 40, WHITE, {155, 155, 155, 255}, 10, 10, 20, 20), "Gray");
    CHECK(int(p->pixels()[size_t(5 * p->w() + 5)]) == 100);
}

TEST_CASE("a photo of a blot on paper becomes the blot without the paper") {
    Image photo = boxed(120, 90, {224, 220, 214, 255}, {30, 28, 33, 255}, 40, 30, 70, 50);
    std::mt19937 random(7);
    for (size_t i = 0; i < photo.pixels.size(); i += 4) {
        const int grain = int(random() % 9) - 4;
        for (size_t c = 0; c < 3; c++) photo.pixels[i + c] = uint8_t(std::clamp(photo.pixels[i + c] + grain, 0, 255));
    }
    const paint::Picture p = tip_from(photo, "Photo");
    CHECK(p->w() == 32);
    CHECK(p->h() == 22);
    CHECK(int(p->pixels()[0]) == 0);
    CHECK(int(p->pixels()[size_t(11 * 32 + 16)]) > 210);
}

TEST_CASE("a tip from a big picture gets smaller, as no brush is as wide, and a grain keeps its size") {
    const Image big = boxed(1602, 8, NOTHING, BLACK, 1, 1, 1601, 7);
    CHECK(tip_from(big, "Bar")->w() == 1024);
    CHECK(tip_from(big, "Bar")->h() == 5);
    CHECK(grain_from(big, "Bar")->w() == 1602);
}

TEST_CASE("a picture with nothing to paint with is refused") {
    CHECK_THROWS_AS(tip_from(boxed(10, 10, WHITE, WHITE, 0, 0, 0, 0), ""), BadFile);
    CHECK_THROWS_AS(tip_from(boxed(10, 10, NOTHING, BLACK, 0, 0, 0, 0), ""), BadFile);
    CHECK_THROWS_AS(tip_from(Image{}, ""), BadFile);
}

TEST_CASE("a grain paints where the picture is white, whatever is around, and keeps its size") {
    const paint::Picture p = grain_from(boxed(16, 8, WHITE, BLACK, 2, 2, 6, 6), "Paper");
    CHECK(p->w() == 16);
    CHECK(p->h() == 8);
    CHECK(int(p->pixels()[0]) == 255);
    CHECK(int(p->pixels()[3 * 16 + 3]) == 0);
    const paint::Picture seen = grain_from(boxed(16, 8, NOTHING, BLACK, 2, 2, 6, 6), "Marks");
    CHECK(int(seen->pixels()[0]) == 0);
    CHECK(int(seen->pixels()[3 * 16 + 3]) == 255);
}
