// Whether exported pictures show what is drawn.
#include <algorithm>

#include "doctest.h"
#include "files/picture.hpp"
#include "paint/pixels.hpp"
#include "samples.hpp"

using namespace samples;
using files::Image;
using files::picture;

namespace {

uint32_t pixel_of(const Image& p, int64_t x, int64_t y) {
    const uint8_t* at = &p.pixels[size_t((y * p.w + x) * 4)];
    return uint32_t(at[0]) | uint32_t(at[1]) << 8 | uint32_t(at[2]) << 16 | uint32_t(at[3]) << 24;
}

// What a picture with a margin shows of a place on the canvas.
uint32_t shown(const Image& p, Area drawn, int64_t x, int64_t y) { return pixel_of(p, x - drawn.x0 + 16, y - drawn.y0 + 16); }

}  // namespace

TEST_CASE("a picture shows the drawing on white paper with a margin") {
    Drawing d;
    line(d, INK, 0x0000ff, {100, 100}, {500, 100});
    const auto [p, shrunk] = picture(d);
    CHECK(shrunk == 1);
    const Area a = *d.bounds();
    CHECK(p.w == a.x1 - a.x0 + 32);
    CHECK(p.h == a.y1 - a.y0 + 32);
    for (int64_t x : {300, 256, 255}) CHECK(shown(p, a, x, 100) == 0xff0000ff);
    CHECK(shown(p, a, 300, 110) == 0xffffffff);
}

TEST_CASE("a picture shows the layers the way they are seen") {
    Drawing d;
    line(d, INK, 0x0000ff, {100, 100}, {500, 100});
    d.add_layer();
    line(d, INK, 0xff0000, {100, 100}, {300, 100});
    d.fade_layer(0.5f);
    d.add_layer();
    line(d, INK, 0, {100, 900}, {500, 900});
    d.toggle_layer(d.layer().id);
    const Image p = picture(d).image;
    const Area a = *d.bounds();
    CHECK(p.h == 16 + 32);
    CHECK(shown(p, a, 200, 100) == 0xff800080);
    CHECK(shown(p, a, 400, 100) == 0xff0000ff);
    d.toggle_layer(d.layers()[0].id);
    d.toggle_layer(d.layers()[1].id);
    CHECK(fault([&] { picture(d); }) == "all that is drawn is hidden");
}

TEST_CASE("a drawing that is too big for a picture is shown smaller") {
    Drawing d;
    line(d, INK, 0, {0, 0}, {10, 0});
    line(d, INK, 0x0000ff, {30'000, 9'000}, {30'100, 9'000});
    const auto [p, shrunk] = picture(d);
    CHECK(shrunk == 4);
    CHECK(uint64_t(p.w) * p.h <= 64'000'000);
    Drawing far;
    line(far, INK, 0, {0, 0}, {10, 0});
    line(far, INK, 0, {9'000'000, 9'000'000}, {9'000'010, 9'000'000});
    CHECK(fault([&] { picture(far); }) == "the drawing is too big for a picture");
}

TEST_CASE("exporting writes a PNG that shows the same") {
    Folder folder;
    Drawing d = sample();
    d.toggle_layer(d.layers()[3].id);  // leave out what is far away
    CHECK(files::export_picture(d, folder / "a.png") == 1);
    const Image p = picture(d).image, back = files::load_image(folder / "a.png").image;
    CHECK(back.w == p.w);
    CHECK(back.h == p.h);
    CHECK((back.pixels == p.pixels));
    CHECK(files::export_picture(d, folder / "bare.png", {}, true) == 1);
    CHECK((files::load_image(folder / "bare.png").image.pixels == picture(d, {}, true).image.pixels));
    CHECK(fault([&] { files::export_picture(d, folder / "no/a.png"); }) == "No such file or directory");
}

TEST_CASE("nothing drawn makes no picture") {
    Folder folder;
    Drawing d;
    CHECK(fault([&] { files::export_picture(d, folder / "a.png"); }) == "nothing is drawn yet");
    CHECK(!std::filesystem::exists(folder / "a.png"));
}

TEST_CASE("reference images round-trip in files and stay out of PNG exports") {
    Drawing d = sample();
    auto add = [](Drawing& to, const char* name, Pose pose, const files::Bytes& png) {
        files::Decoded i = files::decode_image(png);
        return to.add_reference(name, pose, i.image.w, i.image.h, std::move(i.image.pixels), std::move(i.raw));
    };
    const uint64_t one = add(d, "sketch.png", {{150, -40}, 120, 80, 0.25}, tiny_png(220, 40, 80, 255));
    d.fade_reference(one, 0.65f);
    d.set_reference_above(one, false);
    d.toggle_reference(add(d, "palette.png", {{900, 900}, 50, 50, 0}, tiny_png(30, 180, 240, 128)));
    const files::Bytes packed = files::pack(d, {10, 20, 1.5, 0, false});
    CHECK(version_of(packed) == 3);
    files::Opened back = files::unpack(packed);
    REQUIRE(back.drawing.references().size() == 2);
    const Reference &a = back.drawing.references()[0], &b = back.drawing.references()[1];
    CHECK(a.name == "sketch.png");
    CHECK(a.opacity == 0.65f);
    CHECK(a.shown);
    CHECK(!a.above);
    CHECK(a.pose == d.references()[0].pose);
    CHECK((a.pixels == d.references()[0].pixels));
    CHECK(b.name == "palette.png");
    CHECK(!b.shown);
    CHECK(b.above);
    CHECK((files::pack(back.drawing, back.camera) == packed));
    Drawing only;
    add(only, "only.png", {{100, 100}, 50, 50}, tiny_png(255, 0, 0, 255));
    CHECK(fault([&] { picture(only); }) == "nothing is drawn yet");
}

TEST_CASE("a layer that multiplies does so in the file and in the picture too") {
    Drawing d;
    line(d, INK, 0x4080ff, {100, 100}, {500, 100});
    d.add_layer();
    line(d, INK, 0x80ff80, {100, 100}, {300, 100});
    d.mix_layer(Mix::Multiply);
    d.toggle_lock(d.layer().id);
    const files::Bytes packed = files::pack(d, {});
    CHECK(version_of(packed) == 4);
    Drawing back = files::unpack(packed).drawing;
    CHECK(back.layers()[1].mix == Mix::Multiply);
    CHECK(back.layers()[1].locked);
    CHECK(back.layers()[1].shown);
    CHECK(back.layers()[0].mix == Mix::Normal);
    const Area a = *d.bounds();
    const Image p = picture(back).image;
    CHECK(shown(p, a, 200, 100) == 0xff208080);
    CHECK(shown(p, a, 400, 100) == 0xff4080ff);
    d.toggle_lock(d.layer().id);
    CHECK(version_of(files::pack(d, {})) == 4);
    CHECK(d.undo());
    CHECK(version_of(files::pack(d, {})) == 2);
}

TEST_CASE("a picture without paper looks the same on white, and has nothing where nothing is") {
    Drawing d = sample();
    d.toggle_layer(d.layers()[3].id);
    d.choose(d.layers()[2].id);
    line(d, {basic(Tool::Air), 90, 0.6f}, 0x2080f0, {100, 100}, {400, 180});
    const Image white = picture(d).image, bare = picture(d, {}, true).image;
    REQUIRE(bare.w == white.w);
    REQUIRE(bare.h == white.h);
    CHECK(pixel_of(bare, 0, 0) == 0);
    int soft = 0, most = 0;
    for (size_t i = 0; i < bare.pixels.size(); i += 4) {
        const int a = bare.pixels[i + 3];
        soft += a > 0 && a < 255;
        for (size_t k = 0; k < 3; k++) most = std::max(most, std::abs((bare.pixels[i + k] * a + 255 * (255 - a) + 127) / 255 - white.pixels[i + k]));
    }
    CHECK(most <= 1);
    CHECK(soft > 1000);
}

TEST_CASE("a part of the canvas makes a picture of exactly that size") {
    Drawing d;
    line(d, INK, 0x0000ff, {100, 100}, {500, 100});
    // Beyond the drawing on the left, and only a piece of the line on the right.
    const Area part{-37, 95, 263, 296};
    const auto [p, shrunk] = picture(d, part);
    CHECK(p.w == 300);
    CHECK(p.h == 201);
    CHECK(shrunk == 1);
    int other = 0;
    for (int64_t x = part.x0; x < part.x1; x++) other += pixel_of(p, x - part.x0, 5) != on_paper(d.pixel(x, 100));
    CHECK(other == 0);
    CHECK(pixel_of(p, 299, 5) == 0xff0000ff);
    CHECK(pixel_of(p, 0, 5) == 0xffffffff);
    CHECK(pixel_of(p, 137, 200) == 0xffffffff);
    CHECK(fault([&] { picture(d, Area{0, 300, 50, 350}); }) == "nothing is drawn there");
}

TEST_CASE("what the marked layer has in the selected area is cut out, with nothing behind it") {
    Drawing d;
    line(d, INK, 0x00ff00, {0, 0}, {900, 400});
    d.add_layer();
    line(d, INK, 0x0000ff, {100, 100}, {500, 100});
    const Image all = files::cut_out(d, true, 2048);
    const Area a = *d.layer().sheet.bounds();
    CHECK(all.w == a.x1 - a.x0);
    CHECK(all.h == a.y1 - a.y0);
    int other = 0;
    for (int64_t y = a.y0; y < a.y1; y++)
        for (int64_t x = a.x0; x < a.x1; x++) other += pixel_of(all, x - a.x0, y - a.y0) != straight(d.layer().sheet.pixel(x, y));
    CHECK(other == 0);
    // An area with empty paper around the line, which only counts if the picture is not to be trimmed.
    d.select({{200, 50}, {300, 50}, {300, 150}, {200, 150}}, Joins::New);
    const Image whole = files::cut_out(d, false, 2048), trimmed = files::cut_out(d, true, 2048);
    CHECK(whole.w == 100);
    CHECK(whole.h == 100);
    CHECK(pixel_of(whole, 50, 50) == 0xff0000ff);
    CHECK(pixel_of(whole, 50, 10) == 0);
    CHECK(trimmed.w == 100);
    CHECK(trimmed.h == a.y1 - a.y0);
    // What is beside a slanting side is left out, and what the side goes through is there in part.
    d.select({{200, 80}, {240, 80}, {200, 120}}, Joins::New);
    const Image slant = files::cut_out(d, false, 2048);
    CHECK(pixel_of(slant, 5, 20) == 0xff0000ff);
    CHECK(pixel_of(slant, 35, 20) == 0);
    const uint32_t between = pixel_of(slant, 19, 20) >> 24;
    CHECK(between > 0);
    CHECK(between < 255);
}

TEST_CASE("what is too long to be cut out gets smaller") {
    Drawing d;
    line(d, INK, 0, {0, 0}, {5000, 40});
    const Image p = files::cut_out(d, true, 2048);
    CHECK(p.w <= 2048);
    CHECK(p.w > 1024);
    CHECK((pixel_of(p, p.w / 2, p.h / 2) >> 24) > 100);
}

TEST_CASE("nothing on the layer, or beside the selected area, says so") {
    Drawing d;
    CHECK(fault([&] { files::cut_out(d, true, 2048); }) == "the layer “Layer 1” is empty");
    line(d, INK, 0, {0, 0}, {100, 100});
    const std::string beside = "the layer “Layer 1” has nothing in the selected area";
    d.select({{500, 500}, {600, 500}, {600, 600}, {500, 600}}, Joins::New);
    CHECK(fault([&] { files::cut_out(d, true, 2048); }) == beside);
    // Within the box around the line, but not on it.
    d.select({{70, 10}, {90, 10}, {90, 30}, {70, 30}}, Joins::New);
    CHECK(fault([&] { files::cut_out(d, true, 2048); }) == beside);
    // All but the line.
    d.select({{-50, -50}, {150, -50}, {150, 150}, {-50, 150}}, Joins::New);
    d.invert_area();
    CHECK(fault([&] { files::cut_out(d, true, 2048); }) == beside);
}
