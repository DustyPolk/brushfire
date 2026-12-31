// Brushes of GIMP. These tests write their own files, as nobody else's are kept here.
#include <doctest.h>

#include <random>

#include "files/brushes.hpp"
#include "samples.hpp"

using namespace files;
using doctest::Approx;
using paint::Recipe;

namespace {

void put(Bytes& to, uint32_t number) {
    for (int i = 3; i >= 0; i--) to.push_back(uint8_t(number >> (8 * i)));
}
void put(Bytes& to, std::string_view letters) { to.insert(to.end(), letters.begin(), letters.end()); }

struct Cell {
    int w = 3, h = 2;
    Bytes pixels = {255, 0, 0, 200, 100, 50};  // an L, which looks different however it is turned
    int bytes = 1, version = 2, spacing = 10;
    std::string name = "Mark";
};
Bytes written(const Cell& c) {
    Bytes out;
    put(out, uint32_t((c.version == 1 ? 20 : 28) + c.name.size() + 1));
    for (const int x : {c.version, c.w, c.h, c.bytes}) put(out, uint32_t(x));
    if (c.version > 1) {
        put(out, "GIMP");
        put(out, uint32_t(c.spacing));
    }
    put(out, c.name);
    out.push_back(0);
    out.insert(out.end(), c.pixels.begin(), c.pixels.end());
    return out;
}
// Several pictures that take turns.
Bytes written(const std::string& name, const std::vector<Cell>& cells) {
    Bytes out;
    put(out, name + "\n" + std::to_string(cells.size()) + " ncells:" + std::to_string(cells.size()) + " dim:1 rank0:3 sel0:random\n");
    for (const Cell& c : cells) {
        const Bytes one = written(c);
        out.insert(out.end(), one.begin(), one.end());
    }
    return out;
}

Recipe only(const Bytes& file) {
    const Box box = from_gimp(file, "My file");
    REQUIRE(box.brushes.size() == 1);
    CHECK(box.name.empty());  // a single brush is no set
    return box.brushes[0].recipe;
}

}  // namespace

TEST_CASE("brush files of GIMP are told by their marks, or by numbers that fit") {
    for (const int version : {1, 2, 3}) CHECK(is_gimp(written({.version = version})));
    CHECK(is_gimp(written("Three", {{}, {}, {}})));
    CHECK(!is_gimp({}));
    CHECK(!is_gimp(samples::tiny_png(1, 2, 3, 4)));
    const std::string prose = "Shopping\n3 apples\nand some more text that goes on and on, so that it is long enough\n";
    CHECK(!is_gimp({reinterpret_cast<const uint8_t*>(prose.data()), prose.size()}));
    // Version 1 has no mark, so its length has to be right.
    Bytes longer = written({.version = 1});
    longer.push_back(0);
    CHECK(!is_gimp(longer));
}

TEST_CASE("a gray brush comes with its picture, size, gaps and name") {
    const Recipe r = only(written(Cell{}));
    REQUIRE(r.tip);
    CHECK(r.tip->w() == 3);
    CHECK(r.tip->h() == 2);
    CHECK(r.tip->pixels() == Cell{}.pixels);
    CHECK(r.size == 3);
    CHECK(r.spacing == Approx(0.1));
    CHECK(r.name == "Mark");
    CHECK(from_gimp(written(Cell{}), "").left_out.empty());
}

TEST_CASE("the first version has no gaps in its files, so they are as in GIMP") {
    const Recipe r = only(written({.version = 1}));
    CHECK(r.tip->pixels() == Cell{}.pixels);
    CHECK(r.name == "Mark");
    CHECK(r.spacing == Approx(0.25));
}

TEST_CASE("a brush of GIMP says nothing about pressure, so a mouse makes none up either") {
    CHECK(open_brushes(written(Cell{}), "My file").brushes.at(0).recipe.mouse_pressure == 0);
}

TEST_CASE("a brush without a name is called like its file") {
    CHECK(only(written({.name = ""})).name == "My file");
    CHECK(only(written({.name = "Weiß 線"})).name == "Weiß 線");
    const std::string wide = std::string(199, 'x') + "ä";
    CHECK(only(written({.name = wide + "and so on"})).name == wide);  // not half a letter
}

TEST_CASE("a colored brush paints where it is not clear, and says that its colors are gone") {
    const Bytes file = written({.w = 2, .h = 1, .pixels = {10, 20, 30, 255, 200, 200, 200, 40}, .bytes = 4});
    CHECK(only(file).tip->pixels() == Bytes{255, 40});
    CHECK(from_gimp(file, "").left_out == std::vector<std::string>{"Its colors: it paints with the color that is chosen"});
}

TEST_CASE("of several pictures comes the first, and it says so") {
    const Bytes file = written("Leaves", {{}, {.pixels = Bytes(6, 9)}, {.w = 1, .h = 1, .pixels = {7}}});
    CHECK(only(file).name == "Leaves");
    CHECK(only(file).tip->pixels() == Cell{}.pixels);
    CHECK(from_gimp(file, "").left_out == std::vector<std::string>{"All but the first of its 3 pictures were left out. In GIMP they take turns"});
    CHECK(from_gimp(written("One", {{}}), "").left_out.empty());
}

TEST_CASE("a brush of GIMP that is too wide gets as wide as brushes can be") {
    const Bytes file = written({.w = 2000, .h = 1, .pixels = Bytes(2000, 1)});
    CHECK(only(file).size == 500);
    CHECK(only(file).tip->w() == 1024);
    CHECK(from_gimp(file, "").left_out == std::vector<std::string>{"Sizes above 500 px were left out"});
}

TEST_CASE("files of GIMP that make no sense are refused, and it says why") {
    auto fault = [](const Cell& c) { return samples::fault([&] { from_gimp(written(c), ""); }); };
    CHECK(fault({.version = 7}) == "it is of a version of GIMP that is not known here");
    CHECK(fault({.bytes = 3}) == "it has a picture of a kind that is not known here");
    CHECK(fault({.w = 0}) == "it is damaged");
    CHECK(fault({.w = 30'000, .h = 30'000}) == "it is damaged");
    CHECK(fault({.w = 1 << 30, .h = 1 << 30, .bytes = 4}) == "it is damaged");
    CHECK(samples::fault([] { from_gimp({}, ""); }) == "it is damaged");
    Bytes far = written(Cell{});
    far[0] = 0xff;  // where the picture begins
    CHECK(samples::fault([&] { from_gimp(far, ""); }) == "it is damaged");
}

TEST_CASE("a brush of GIMP that was cut off or changed is refused, or stays within its limits") {
    std::mt19937 random(5);
    for (const Bytes& whole : {written(Cell{}), written({.version = 1}), written("Two", {{}, {}})}) {
        const size_t needed = whole.size() - (whole[0] == 'T' ? written(Cell{}).size() : 0);  // the second picture does not count
        for (size_t n = 0; n < needed; n++) CHECK_THROWS_AS(from_gimp({whole.data(), n}, ""), BadFile);
        for (int i = 0; i < 3000; i++) {
            Bytes bad = whole;
            for (int k = 0; k <= i % 3; k++) bad[random() % bad.size()] = uint8_t(random() % 2 ? random() : 0xff);
            is_gimp(bad);
            try {
                const Recipe r = only(bad);
                for (const paint::Setting& s : paint::settings()) {
                    if (!(s.get(r) >= s.least && s.get(r) <= s.most)) FAIL_CHECK(s.key << " is " << s.get(r));
                }
            } catch (const BadFile&) {}
        }
    }
}
