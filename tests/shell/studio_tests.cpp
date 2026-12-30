// The studio in its window, and the pictures that files and the canvas give to its brush.
#include <fstream>

#include "app/acting.hpp"
#include "app/studio.hpp"
#include "files/samples.hpp"
#include "hidden.hpp"

using namespace app;
using paint::Section;
using samples::Folder, samples::INK;
using On = Studio::Spot;
using W = Studio::What;

namespace {

void write_png(const std::string& path, uint32_t w, uint32_t h) {
    files::Bytes px;
    for (uint32_t i = 0; i < w * h; i++) px.insert(px.end(), {uint8_t(i % 5 * 60), uint8_t(i % 5 * 60), uint8_t(i % 5 * 60), 255});
    const files::Bytes png = files::encode_png(w, h, px);
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
}

// Presses something in the studio.
void click_on(App& a, On spot, uint64_t ms = 0) {
    const auto f = a.studio->where(spot);
    REQUIRE(f);
    const double x = (f->x + f->w / 2) * a.scale, y = (f->y + f->h / 2) * a.scale;
    a.press(Button::Left, hand(x, y, ms));
    a.release(Button::Left, hand(x, y, ms + 30));
}

void rest(App& a) {
    for (uint64_t i = 1; a.is_busy() && i < 5000; i++) a.tick(2'000'000'000 + i * 8'000'000);
    REQUIRE_FALSE(a.is_busy());
}

}  // namespace

TEST_CASE("a picture file becomes the tip or the grain of the brush in the studio") {
    const Folder folder;
    write_png(folder / "Oak leaf.png", 30, 20);
    std::ofstream(folder / "broken.png") << "no picture";
    Hidden d;
    d.app.change_brush("ink");
    d.app.studio->section = Section::Shape;
    d.picked(Picking::Picture, folder / "Oak leaf.png");
    REQUIRE(d.app.studio->recipe().tip);
    CHECK(d.app.studio->recipe().tip->name() == "Oak leaf");
    CHECK_FALSE(d.app.studio->recipe().grain);
    d.app.studio->section = Section::Grain;
    d.picked(Picking::Picture, folder / "Oak leaf.png");
    REQUIRE(d.app.studio->recipe().grain);
    CHECK(d.app.studio->recipe().grain->w() == 30);
    const paint::Recipe before = d.app.studio->recipe();
    d.picked(Picking::Picture, folder / "broken.png");
    CHECK(says(d.app, "Could not open broken.png: "));
    d.picked(Picking::Picture, "");  // none was picked
    CHECK(d.app.studio->recipe() == before);
    // The studio may have been closed meanwhile.
    d.app.studio.reset();
    d.picked(Picking::Picture, folder / "Oak leaf.png");
    CHECK_FALSE(d.app.studio);
}

TEST_CASE("what is drawn on the canvas becomes a tip") {
    Hidden d;
    d.app.change_brush("ink");
    click_on(d.app, {W::Section, size_t(Section::Shape)});
    click_on(d.app, {W::Picture, 0}, 1000);
    click_on(d.app, {W::FromCanvas}, 2000);
    d.attend();
    CHECK(says(d.app, "Could not take a picture from the canvas: the layer “Layer 1” is empty"));
    CHECK_FALSE(d.app.studio->recipe().tip);
    samples::line(d.app.drawing, INK, 0, {100, 100}, {160, 100});
    click_on(d.app, {W::FromCanvas}, 3000);
    d.attend();
    REQUIRE(d.app.studio->recipe().tip);
    CHECK(d.app.studio->recipe().tip->name() == "Layer 1");
    CHECK(d.app.studio->recipe().tip->w() >= 60);
    CHECK(d.app.studio->recipe().tip->h() < 20);
    // For a grain all of the selected area counts.
    d.app.drawing.select({{90, 60}, {170, 60}, {170, 140}, {90, 140}}, paint::Joins::New);
    click_on(d.app, {W::Section, size_t(Section::Grain)}, 4000);
    click_on(d.app, {W::Picture, 1}, 5000);
    click_on(d.app, {W::FromCanvas}, 6000);
    d.attend();
    REQUIRE(d.app.studio->recipe().grain);
    CHECK(d.app.studio->recipe().grain->w() == 80);
    CHECK(d.app.studio->recipe().grain->h() == 80);
}

TEST_CASE("the studio covers the drawing, which is there again after that") {
    Hidden d(1280, 800);
    d.app.resize(1280, 800, 1);
    samples::line(d.app.drawing, {paint::basic(paint::Tool::Marker), 300, 1, 0}, 0x0000ff, {700, 120}, {900, 120});
    CHECK(d.seen(700, 60) == 0xff0000);
    d.app.change_brush("ink");
    click_on(d.app, {W::Clear});
    rest(d.app);
    CHECK(d.seen(700, 60) == 0xffffff);
    click_on(d.app, {W::Paper}, 1000);
    CHECK(d.seen(700, 60) != 0xffffff);
    // What is painted on the pad shows where the hand was.
    d.app.library.sliders("ink")->size = 40;
    const Frame p = d.app.studio->paper();
    drag(d.app, Button::Left, p.x + 100, p.y + 200, p.x + 300, p.y + 200);
    rest(d.app);
    CHECK(d.seen(int(p.x) + 200, int(p.y) + 200) == d.app.color.rgb());
    d.app.studio.reset();
    CHECK(d.seen(700, 60) == 0xff0000);
}

TEST_CASE("all of the studio can be drawn in any window, and shows which section is open") {
    for (const auto& [w, h, scale] : {std::tuple{480, 320, 1.0}, {900, 600, 1.25}, {1280, 800, 2.0}}) {
        Hidden d(w, h);
        d.app.resize(w, h, scale);
        d.app.change_brush("pencil");
        for (int i = 0; i < paint::SECTIONS; i++) {
            click_on(d.app, {W::Section, size_t(i)}, uint64_t(i) * 1000);
            const Frame row = *d.app.studio->where({W::Section, size_t(i)});
            CHECK(d.seen(int((row.x + 6) * scale), int((row.y + row.h / 2) * scale)) == 0x363691);
            // Down to the last setting, with a list that is open and a number that is typed.
            for (const Studio::Part& part : d.app.studio->parts(Studio::Panel::Settings)) {
                if (part.spot.what == W::List || part.spot.what == W::Picture || part.spot.what == W::AddSecond) d.app.studio->open = part.spot;
                if (part.spot.what == W::Number) d.app.studio->typing = Studio::Typing{part.spot, Line::of("35")};
            }
            for (int k = 0; k < 40; k++) {
                const Frame f = d.app.studio->frame(Studio::Panel::Settings);
                d.app.wheel(0, -4, hand((f.x + 5) * scale, (f.y + 5) * scale, 0));
                d.seen(0, 0);
            }
        }
        d.app.studio->asks = true;
        const Frame save = *d.app.studio->where({W::Answer, 0});
        CHECK(d.seen(int((save.x + 5) * scale), int((save.y + 5) * scale)) == 0x363691);
    }
}

TEST_CASE("a tip and a grain of any size can be shown") {
    Hidden d;
    d.app.change_brush("ink");
    for (const auto& [w, h] : {std::pair{1, 1}, {3, 200}, {700, 2}, {257, 255}}) {
        const auto picture = std::make_shared<const paint::Gray>(w, h, std::vector<uint8_t>(size_t(w * h), 255), "Some");
        for (const Section s : {Section::Shape, Section::Grain}) {
            d.app.studio->section = s;
            d.app.studio->open = On{W::Picture, size_t(s == Section::Grain)};
            d.app.studio->take_picture(picture);
            const Frame f = *d.app.studio->where({W::Picture, size_t(s == Section::Grain)});
            // In the middle there is paint, although only a little of it if the picture is very thin.
            CHECK((d.seen(int(f.x + 16 + 32), int(f.y + 8 + 32)) & 255) > 0x30);
        }
    }
}

TEST_CASE("the system is asked for letters as long as something is typed") {
    Hidden d;
    int n = 0;
    SDL_Window** const all = SDL_GetWindows(&n);
    REQUIRE(n == 1);
    SDL_Window* const window = all[0];
    SDL_free(all);
    d.app.change_brush("ink");
    d.seen(0, 0);
    CHECK_FALSE(SDL_TextInputActive(window));
    click_on(d.app, {W::Title});
    d.seen(0, 0);
    CHECK(SDL_TextInputActive(window));
    d.app.key(KEY_ENTER, {}, false);
    d.seen(0, 0);
    CHECK_FALSE(SDL_TextInputActive(window));
}
