// Whether a drawing comes back from its file the way it was.
#include <sys/stat.h>
#include <unistd.h>

#include <cmath>

#include "doctest.h"
#include "samples.hpp"

using namespace samples;
using files::Bytes;

namespace {

void check_same(const Drawing& a, const Drawing& b) {
    REQUIRE(a.layers().size() == b.layers().size());
    CHECK(a.at() == b.at());
    for (size_t i = 0; i < a.layers().size(); i++) {
        const Layer &x = a.layers()[i], &y = b.layers()[i];
        CHECK(x.name == y.name);
        CHECK(x.opacity == y.opacity);
        CHECK(x.shown == y.shown);
        REQUIRE(x.sheet.sorted_keys() == y.sheet.sorted_keys());
        for (Key k : x.sheet.keys()) CHECK((x.sheet.tile(0, k)->pixels == y.sheet.tile(0, k)->pixels));
    }
}

Bytes from_base64(std::string_view text) {
    const std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    Bytes out;
    uint32_t bits = 0;
    int have = 0;
    for (char c : text) {
        size_t v = letters.find(c);
        if (v == std::string_view::npos) continue;
        bits = bits << 6 | uint32_t(v);
        if ((have += 6) >= 8) out.push_back(uint8_t(bits >> (have -= 8)));
    }
    return out;
}

// Two dots of ink, saved by the first Bloodraw, which had no layers.
constexpr std::string_view FIRST =
    "QkxPT0RSQVcBAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAPA/AgAAAAAAAAAAAAAAYwAAACi1L/2kAAAEAHwCAKgAADMAAACwAAAA"
    "9rAz//awsPb2sLASgLD22gF23m657P0H+FT7D9CpgAcVEAIf/AbIIfAEgBXA2S865A/I1V13X2SEd+vNrG4mgoE52AEDABAAcbfj"
    "cAEAAAABAAAAYgAAACi1L/2kAAAEAHQCAKgAADMAAACwAAAA9rAz//awsPb2sLASgLD22gFW37vksvcf4FPtP0CnAh5UQAh88Bsg"
    "h8ATAFYAZ7/okD8gV3fdfZER3q03s7qZiCiwAwMAEAD9q+FR";

}  // namespace

TEST_CASE("a drawing comes back from its file as it was") {
    Drawing d = sample();
    Camera camera{.x = -123.5, .y = 77.25, .zoom = 1.75};
    files::Opened back = files::unpack(files::pack(d, camera));
    CHECK(back.camera == camera);
    CHECK(d.layers()[0].sheet.count() > 3);
    CHECK(d.layers().size() == 4);
    CHECK(d.at() == 1);
    check_same(d, back.drawing);
    // And packs to the same bytes again.
    CHECK((files::pack(back.drawing, back.camera) == files::pack(d, camera)));
}

TEST_CASE("an empty drawing can be kept too") {
    files::Opened back = files::unpack(files::pack(Drawing(), Camera()));
    CHECK(back.drawing.layers().size() == 1);
    CHECK(back.drawing.layer().sheet.count() == 0);
}

TEST_CASE("the smallest files are the ones of the specification, byte for byte (14.4)") {
    const Bytes empty = {
        0x42, 0x4c, 0x4f, 0x4f, 0x44, 0x52, 0x41, 0x57, 2, 0, 0, 0,  //
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,              //
        0, 0, 0, 0, 0, 0, 0xf0, 0x3f,                                //
        1, 0, 0, 0, 0, 0, 0, 0,                                      //
        1, 0, 0, 0, 0, 0, 0x80, 0x3f, 7, 0, 0, 0, 0x4c, 0x61, 0x79, 0x65, 0x72, 0x20, 0x31,  //
        0, 0, 0, 0};
    CHECK(empty.size() == 67);
    Drawing d;
    CHECK((files::pack(d, Camera()) == empty));
    d.toggle_lock(d.layer().id);
    Bytes locked = empty;
    locked[8] = 4;
    locked[44] = 3;
    locked.insert(locked.end(), 4, 0);
    CHECK((files::pack(d, Camera()) == locked));
}

TEST_CASE("a drawing from before there were layers opens with all of it on one") {
    Bytes packed = from_base64(FIRST);
    REQUIRE(packed.size() == 261);
    for (uint8_t version : {1, 0}) {
        packed[8] = version;
        Drawing d = files::unpack(packed).drawing;
        CHECK(d.layers().size() == 1);
        CHECK(d.at() == 0);
        CHECK(d.layer().name == "Layer 1");
        CHECK(d.layer().shown);
        CHECK(d.layer().opacity == 1);
        CHECK(d.layer().sheet.count() == 2);
        CHECK(d.pixel(100, 100) == 0xff000000);
        CHECK(d.pixel(300, 260) == 0xff000000);
        CHECK(d.pixel(200, 200) == 0);
    }
}

TEST_CASE("saving and opening go through a file") {
    Folder folder;
    Drawing d = sample();
    files::save(d, Camera(), folder / "a.bloodraw");
    check_same(d, files::open(folder / "a.bloodraw").drawing);
    CHECK(fault([&] { files::open(folder / "b.bloodraw"); }) == "No such file or directory");
    CHECK(fault([&] { files::open(folder.path); }) == "Is a directory");
    CHECK(fault([&] { files::save(d, Camera(), folder / "no/a.bloodraw"); }) == "No such file or directory");
    // Nothing else is left in the folder.
    CHECK(std::distance(std::filesystem::directory_iterator(folder.path), {}) == 1);
}

TEST_CASE("saving keeps the rights of a file, and links to it stay links") {
    Folder folder;
    Drawing d;
    auto rights = [&](const std::string& path) {
        struct stat s;
        REQUIRE(::stat(path.c_str(), &s) == 0);
        return s.st_mode & 07777;
    };
    const mode_t mask = ::umask(022);
    files::save(d, Camera(), folder / "a.bloodraw");
    CHECK(rights(folder / "a.bloodraw") == 0644);
    REQUIRE(::chmod((folder / "a.bloodraw").c_str(), 0600) == 0);
    REQUIRE(::symlink("a.bloodraw", (folder / "link.bloodraw").c_str()) == 0);
    line(d, INK, 0, {0, 0}, {50, 0});
    files::save(d, Camera(), folder / "link.bloodraw");
    CHECK(std::filesystem::is_symlink(folder / "link.bloodraw"));
    CHECK(rights(folder / "a.bloodraw") == 0600);
    check_same(d, files::open(folder / "a.bloodraw").drawing);
    // A link to a file that is not there yet makes that file.
    REQUIRE(::symlink("new.bloodraw", (folder / "early.bloodraw").c_str()) == 0);
    files::save(d, Camera(), folder / "early.bloodraw");
    CHECK(std::filesystem::is_symlink(folder / "early.bloodraw"));
    CHECK(rights(folder / "new.bloodraw") == 0644);
    ::umask(mask);
}

TEST_CASE("a file that was cut short or changed is refused, and never crashes") {
    const Bytes whole = files::pack(sample(), Camera());
    for (size_t n = 0; n < whole.size(); n += n < 120 ? 1 : 97)
        CHECK(fault([&] { files::unpack(std::span(whole).first(n)); }) != "");
    // Changing a byte may go unseen, as when it is a byte of a pixel, but it is never worse than that.
    for (size_t at = 0; at < whole.size(); at += at < 120 ? 1 : 211) {
        Bytes other = whole;
        other[at] ^= 0x5a;
        fault([&] { files::unpack(other); });
    }
    const std::string gif = "GIF89a, and so on and on and on";
    CHECK(fault([&] { files::unpack(Bytes(gif.begin(), gif.end())); }) == "it is not a Bloodraw drawing");
    CHECK(fault([&] { files::unpack({}); }) == "it is not a Bloodraw drawing");
    Bytes newer = whole;
    newer[8] = 5;
    CHECK(fault([&] { files::unpack(newer); }) == "it is from a newer Bloodraw");
    // Bytes after the end do not matter.
    Bytes longer = whole;
    longer.insert(longer.end(), 9, 0xff);
    CHECK(fault([&] { files::unpack(longer); }) == "");
}

TEST_CASE("each kind of damage is told") {
    const Bytes good = files::pack(Drawing(), Camera());
    auto with = [&](size_t at, std::initializer_list<uint8_t> bytes) {
        Bytes out = good;
        for (uint8_t b : bytes) out.at(at++) = b;
        return out;
    };
    auto why = [&](const Bytes& b) { return fault([&] { files::unpack(b); }); };
    CHECK(why(with(36, {0, 0, 0, 0})) == "it is damaged");              // no layers
    CHECK(why(with(36, {0xff, 0xff, 0xff, 0xff})) == "it is damaged");  // more than there are
    CHECK(why(with(48, {0, 0, 0xc0, 0x7f})) == "it is damaged");        // the opacity is no number
    CHECK(why(with(48, {0, 0, 0, 0x40})) == "it is damaged");           // or 2
    CHECK(why(with(52, {0xff, 0xff, 0xff, 0x7f})) == "it is damaged");  // a name that does not end
    CHECK(why(with(56, {0xc0, 0x80})) == "it is damaged");              // letters that are none
    CHECK(why(with(56, {0xed, 0xa0, 0x80})) == "it is damaged");
    CHECK(why(with(63, {0xff, 0xff, 0xff, 0xff})) == "it is damaged");  // more tiles than there are
    // A mark beyond the last layer means the last one, and a camera that makes no sense is left out.
    CHECK(files::unpack(with(40, {9, 0, 0, 0})).drawing.at() == 0);
    CHECK(files::unpack(with(34, {0, 0})).camera == Camera());
    CHECK(files::unpack(with(18, {0xf8, 0x7f})).camera == Camera());

    // The same tile twice.
    Drawing d;
    line(d, INK, 0, {100, 100}, {120, 100});
    Bytes two = files::pack(d, Camera());
    const Bytes tile(two.begin() + 67, two.end());
    two[63] = 2;
    two.insert(two.end(), tile.begin(), tile.end());
    CHECK(why(two) == "it is damaged");
    two[67 + tile.size()] = 1;  // now it is another one
    CHECK(why(two) == "");
}

TEST_CASE("names get an ending if they have none") {
    CHECK(files::with_ending("/home/me/cat", files::ENDING) == "/home/me/cat.bloodraw");
    CHECK(files::with_ending("/home/me.too/cat", ".png") == "/home/me.too/cat.png");
    CHECK(files::with_ending("cat.bloodraw", files::ENDING) == "cat.bloodraw");
    CHECK(files::with_ending(".cat", ".png") == ".cat.png");
}

TEST_CASE("reference images and locks come back, and only a drawing that needs it has a newer file") {
    std::vector<Reference> refs(2);
    const Bytes one = tiny_png(220, 40, 80, 255), two = tiny_png(30, 180, 240, 128);
    refs[0] = {.name = "sketch.png", .pose = {{150, -40}, 120, 80, 0.25}, .opacity = 0.65f, .above = false, .pixels = {}, .raw = one};
    refs[1] = {.name = "palette.png", .pose = {{900, 900}, 50, 50, 0}, .shown = false, .pixels = {}, .raw = two};
    std::vector<Layer> layers(2);
    layers[0].name = "a";
    layers[1].name = "b";
    Drawing d(std::move(layers), 1, refs);
    const Bytes packed = files::pack(d, {10, 20, 1.5, 0, false});
    CHECK(version_of(packed) == 3);
    files::Opened back = files::unpack(packed);
    CHECK(back.camera == Camera{10, 20, 1.5, 0, false});
    REQUIRE(back.drawing.references().size() == 2);
    const Reference &a = back.drawing.references()[0], &b = back.drawing.references()[1];
    CHECK(a.name == "sketch.png");
    CHECK(a.opacity == 0.65f);
    CHECK(a.shown);
    CHECK(!a.above);
    CHECK(a.pose == refs[0].pose);
    CHECK(a.w == 4);
    CHECK(a.h == 4);
    CHECK((a.pixels == files::decode_image(one).image.pixels));
    CHECK(b.name == "palette.png");
    CHECK(!b.shown);
    CHECK(b.above);
    CHECK((files::pack(back.drawing, back.camera) == packed));
    for (size_t n = packed.size() - 40; n < packed.size(); n += 3) CHECK(fault([&] { files::unpack(std::span(packed).first(n)); }) != "");

    d.toggle_lock(d.layers()[0].id);
    const Bytes locked = files::pack(d, Camera());
    CHECK(version_of(locked) == 4);
    Drawing again = files::unpack(locked).drawing;
    CHECK(again.layers()[0].locked);
    CHECK(!again.layers()[1].locked);
    CHECK(again.references().size() == 2);
    d.toggle_lock(d.layers()[0].id);
    d.mix_layer(Mix::Multiply);
    CHECK(version_of(files::pack(d, Camera())) == 4);
    CHECK(files::unpack(files::pack(d, Camera())).drawing.layer().mix == Mix::Multiply);
}
