#include "doctest.h"
#include "files/brushes.hpp"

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
