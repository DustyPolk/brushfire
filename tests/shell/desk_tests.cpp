// What the app does with files, in a window that nobody sees.
#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <fstream>

#include "app/acting.hpp"
#include "app/studio.hpp"
#include "files/samples.hpp"
#include "hidden.hpp"

using namespace app;
using samples::Folder, samples::INK;

namespace {

// While it lives, there are only so many more bytes to be had.
struct Scarce {
    rlimit was;
    explicit Scarce(rlim_t more) {
        std::ifstream told("/proc/self/statm");
        rlim_t pages = 0;
        told >> pages;
        ::getrlimit(RLIMIT_AS, &was);
        const rlimit now{pages * rlim_t(::sysconf(_SC_PAGESIZE)) + more, was.rlim_max};
        ::setrlimit(RLIMIT_AS, &now);
    }
    ~Scarce() { ::setrlimit(RLIMIT_AS, &was); }
};

}  // namespace

TEST_CASE("the picker shows the drawings of now and those from when the app was called Bloodraw") {
    const auto words = picker_words(Picking::Open, "");
    CHECK(std::find(words.begin(), words.end(), "--file-filter=Brushfire drawings | *.brushfire *.bloodraw") != words.end());
}

// Zenity 4 shows the folder that the last part of a path is in, so there has to be something behind the one that is meant.
TEST_CASE("the picker begins in a folder, and not in the one above") {
    auto start = [](const std::string& path) {
        const auto words = picker_words(Picking::Open, path);
        const auto it = std::find_if(words.begin(), words.end(), [](const std::string& w) { return w.starts_with("--filename="); });
        return it == words.end() ? "" : it->substr(std::string("--filename=").size());
    };
    CHECK(start("/home/somebody/Pictures/").starts_with("/home/somebody/Pictures/"));
    CHECK_FALSE(start("/home/somebody/Pictures/").ends_with('/'));
    CHECK(start("/home/somebody/Cat.brushfire") == "/home/somebody/Cat.brushfire");
    CHECK(start("") == "");
}

TEST_CASE("once it is saved, the app ends without waiting for the hand") {
    const Folder folder;
    Hidden d;
    d.app.path = folder / "a.brushfire";
    samples::line(d.app.drawing, INK, 0, {0, 0}, {100, 100});
    d.app.key('q', {.ctrl = true}, false);
    d.attend();
    CHECK(!d.over);
    d.app.key(KEY_ENTER, {}, false);  // "Save"
    d.attend();
    CHECK(!d.app.is_unsaved());
    CHECK(d.over);
}

TEST_CASE("two things wished for before the next picture are both done") {
    const Folder folder;
    Hidden d;
    d.app.path = folder / "a.brushfire";
    samples::line(d.app.drawing, INK, 0, {0, 0}, {100, 100});
    d.presses(SDLK_S, SDL_KMOD_CTRL);
    d.presses(SDLK_V, SDL_KMOD_CTRL);
    d.attend();
    CHECK(!d.app.is_unsaved());
    CHECK(d.app.note == "Nothing in the clipboard is an image");
}

TEST_CASE("Ctrl+V puts the text of the clipboard into what is typed, in the studio as well") {
    Hidden d;
    d.app.open_library();
    click_on(d.app, Panel::Library, {What::Search});
    d.app.write("my ");
    SDL_SetClipboardText("soft\nbrush\xff");
    d.presses(SDLK_V, SDL_KMOD_CTRL);
    CHECK(d.app.browse.search.text == "my softbrush\ufffd");
    CHECK(d.app.note.empty());
    CHECK(d.app.is_writing());

    d.presses(SDLK_ESCAPE);
    d.app.change_brush(d.app.in_hand);
    const Frame title = d.app.studio->where({Studio::What::Title}).value();
    click(d.app, title.x + title.w / 2, title.y + title.h / 2);
    d.presses(SDLK_V, SDL_KMOD_CTRL);
    d.presses(SDLK_RETURN);
    CHECK(d.app.studio->recipe().name == "softbrush\ufffd");
}

TEST_CASE("the canvas is shown in a window as wide as two large screens, however it is zoomed and turned") {
    Hidden d(7680, 2160);
    d.app.resize(7680, 2160, 1);
    const auto camera = d.app.camera;
    samples::line(d.app.drawing, {paint::basic(paint::Tool::Marker), 200, 1, 0}, 0x0000ff, {960, 1000}, {1040, 1000});
    CHECK(d.seen(1000, 1000) == 0xff0000);
    d.app.camera.zoom_to(0, 0, 0.512);
    CHECK(d.seen(512, 512) == 0xff0000);
    d.app.camera = camera;
    samples::line(d.app.drawing, {paint::basic(paint::Tool::Marker), 200, 1, 0}, 0xff0000, {960, 1000}, {1040, 1000});
    CHECK(d.seen(1000, 1000) == 0x0000ff);
    d.app.camera.zoom_to(0, 0, 0.512);
    d.app.camera.turn_to(512, 512, 0.7);
    CHECK(d.seen(512, 512) == 0x0000ff);
}

TEST_CASE("the canvas is shown from a smaller copy where the usual one would be over what the graphics card can take") {
    Hidden d(7680, 4320);
    d.app.resize(7680, 4320, 1);
    samples::line(d.app.drawing, {paint::basic(paint::Tool::Marker), 200, 1, 0}, 0x0000ff, {960, 1000}, {1040, 1000});
    d.app.camera.zoom_to(0, 0, 0.512);
    d.app.camera.turn_to(512, 512, 0.7);
    CHECK(d.seen(512, 512) == 0xff0000);
}

TEST_CASE("a reference image that is longer than the graphics card can take is shown all the same") {
    Hidden d;
    d.app.key(KEY_TAB, {}, false);  // no panels in the way
    constexpr uint32_t LONG = 40'001, HIGH = 41;
    std::vector<uint8_t> pixels;
    // Its left half is red, and the other one blue.
    for (uint32_t y = 0; y < HIGH; y++)
        for (uint32_t x = 0; x < LONG; x++) {
            const bool left = x < LONG / 2;
            pixels.insert(pixels.end(), {uint8_t(left ? 255 : 0), 0, uint8_t(left ? 0 : 255), 255});
        }
    d.app.drawing.add_reference("long", {{400, 300}, 380, 40}, LONG, HIGH, std::move(pixels), {});
    CHECK(d.seen(300, 300) == 0xff0000);
    CHECK(d.seen(500, 300) == 0x0000ff);
}

#ifndef BRUSHFIRE_SANITIZE  // which needs all addresses for itself
TEST_CASE("a file that memory is too small for leaves the drawing as it is") {
    const Folder folder;
    const std::string big = folder / "big.brushfire";
    std::ofstream(big) << "BRUSHFIRE";
    REQUIRE(::truncate(big.c_str(), 1'000'000'000) == 0);
    Hidden d;
    samples::line(d.app.drawing, INK, 0, {0, 0}, {100, 100});
    {
        const Scarce memory(300'000'000);
        d.load(big);
        CHECK(d.app.note == "Could not open big.brushfire: there is not enough memory");
        d.add_ref_file(big);
        CHECK(d.app.note == "Could not open big.brushfire: there is not enough memory");
    }
    CHECK(d.app.is_unsaved());
    CHECK(d.app.drawing.pixel(50, 50) == 0xff000000);
}
#endif
