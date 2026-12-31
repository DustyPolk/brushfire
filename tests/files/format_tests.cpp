// Whether a drawing comes back from its file the way it was.
#include <sys/stat.h>
#include <unistd.h>

#include <cmath>

#include "doctest.h"
#include "files/letters.hpp"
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

TEST_CASE("the smallest files are the ones of the specification, byte for byte but for the name at their beginning (14.4)") {
    const Bytes empty = {
        'B', 'R', 'U', 'S', 'H', 'F', 'I', 'R', 2, 0, 0, 0,          //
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

TEST_CASE("a drawing from when the app was called Bloodraw opens, and gets the new name when it is packed again") {
    const Bytes now = files::pack(sample(), {});
    Bytes old = now;
    const std::string_view name = "BLOODRAW";
    std::copy(name.begin(), name.end(), old.begin());
    const files::Opened back = files::unpack(old);
    check_same(sample(), back.drawing);
    CHECK((files::pack(back.drawing, back.camera) == now));
}

TEST_CASE("saving and opening go through a file") {
    Folder folder;
    Drawing d = sample();
    files::save(d, Camera(), folder / "a.brushfire");
    check_same(d, files::open(folder / "a.brushfire").drawing);
    CHECK(fault([&] { files::open(folder / "b.brushfire"); }) == "No such file or directory");
    CHECK(fault([&] { files::open(folder.path); }) == "Is a directory");
    CHECK(fault([&] { files::save(d, Camera(), folder / "no/a.brushfire"); }) == "No such file or directory");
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
    files::save(d, Camera(), folder / "a.brushfire");
    CHECK(rights(folder / "a.brushfire") == 0644);
    REQUIRE(::chmod((folder / "a.brushfire").c_str(), 0600) == 0);
    REQUIRE(::symlink("a.brushfire", (folder / "link.brushfire").c_str()) == 0);
    line(d, INK, 0, {0, 0}, {50, 0});
    files::save(d, Camera(), folder / "link.brushfire");
    CHECK(std::filesystem::is_symlink(folder / "link.brushfire"));
    CHECK(rights(folder / "a.brushfire") == 0600);
    check_same(d, files::open(folder / "a.brushfire").drawing);
    // A link to a file that is not there yet makes that file.
    REQUIRE(::symlink("new.brushfire", (folder / "early.brushfire").c_str()) == 0);
    files::save(d, Camera(), folder / "early.brushfire");
    CHECK(std::filesystem::is_symlink(folder / "early.brushfire"));
    CHECK(rights(folder / "new.brushfire") == 0644);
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
    CHECK(fault([&] { files::unpack(Bytes(gif.begin(), gif.end())); }) == "it is not a Brushfire drawing");
    CHECK(fault([&] { files::unpack({}); }) == "it is not a Brushfire drawing");
    Bytes newer = whole;
    newer[8] = 6;
    CHECK(fault([&] { files::unpack(newer); }) == "it is from a newer Brushfire");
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
    CHECK(why(with(63, {0xff, 0xff, 0xff, 0xff})) == "it is damaged");  // more tiles than there are
    // A mark beyond the last layer means the last one, and a camera that makes no sense is left out.
    CHECK(files::unpack(with(40, {9, 0, 0, 0})).drawing.at() == 0);
    CHECK(files::unpack(with(34, {0, 0})).camera == Camera());
    CHECK(files::unpack(with(18, {0xf8, 0x7f})).camera == Camera());
    CHECK(files::unpack(with(18, {0x37, 0x7e})).camera == Camera());  // about 1e300, where whole numbers end long before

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

TEST_CASE("a name that is no proper text never costs the drawing") {
    // Files may be called anything, and an image is called like its file.
    Drawing d;
    const Bytes png = tiny_png(1, 2, 3, 255);
    d.add_reference("caf\xe9.png", {{0, 0}, 4, 4, 0}, 4, 4, files::decode_image(png).image.pixels, png);
    const Bytes file = files::pack(d, Camera());
    CHECK(files::unpack(file).drawing.references()[0].name == "caf\ufffd.png");
    // It is written as proper text, which older apps can read as well.
    CHECK(files::is_utf8(std::span(file).subspan(file.size() - png.size() - 4 - 10, 10)));
    // Files that were written before that was so are not lost.
    Bytes old = files::pack(Drawing(), Camera());
    old[56] = 0xc0;
    CHECK(files::unpack(old).drawing.layer().name == "\ufffdayer 1");
}

TEST_CASE("an image beyond the end of the canvas comes back to it") {
    Drawing d;
    const Bytes png = tiny_png(1, 2, 3, 255);
    for (double far : {-1e308, 1e308}) d.add_reference("a", {{far, far}, 1.5e308, 1, 0}, 4, 4, files::decode_image(png).image.pixels, png);
    const files::Opened o = files::unpack(files::pack(d, Camera()));
    for (const Reference& r : o.drawing.references()) {
        CHECK(std::abs(r.pose.mid.x) <= REACH);
        CHECK(std::abs(r.pose.mid.y) <= REACH);
        CHECK(r.pose.w <= REACH);
        CHECK(r.pose.h == 1);
    }
    for (double x : {0.0, 1e10, -9e15}) CHECK(!o.drawing.reference_at({x, 5}));
}

TEST_CASE("only what is a file is read") {
    const Folder folder;
    REQUIRE(::mkfifo((folder / "pipe").c_str(), 0600) == 0);
    for (const std::string& path : {std::string("/dev/zero"), std::string("/dev/null"), folder / "pipe"})
        CHECK(fault([&] { files::read_file(path); }) == "it is not a file");
    CHECK(fault([&] { files::read_file(folder.path); }) == "Is a directory");
    const std::string vast = folder / "vast";
    files::write_file(vast, {}, false);
    if (::truncate(vast.c_str(), off_t(files::memory() + 1)) == 0) CHECK(fault([&] { files::read_file(vast); }) == "it is too large");
}

TEST_CASE("a drawing that would not fit into memory is refused before it fills it") {
    // Tiles in one color take up next to nothing in a file.
    Drawing one;
    line(one, INK, 0, {100, 100}, {120, 100});
    Bytes file = files::pack(one, Camera());
    const uint64_t most = files::memory() / (AREA * 4) + 1;
    REQUIRE(most < 10'000'000);
    for (size_t i = 0; i < 4; i++) file[63 + i] = uint8_t(most >> (i * 8));
    file.resize(file.size() + most * 24);  // long enough to have that many
    CHECK(fault([&] { files::unpack(file); }) == "it needs more memory than there is");
}

TEST_CASE("names get an ending if they have none") {
    CHECK(files::with_ending("/home/me/cat", files::ENDING) == "/home/me/cat.brushfire");
    CHECK(files::with_ending("/home/me.too/cat", ".png") == "/home/me.too/cat.png");
    CHECK(files::with_ending("cat.brushfire", files::ENDING) == "cat.brushfire");
    CHECK(files::with_ending(".cat", ".png") == ".cat.png");
    CHECK(files::with_ending("cat.bloodraw", files::ENDING) == "cat.bloodraw");
}

TEST_CASE("a picture of a drawing is named without the ending of the drawing, also the old one") {
    CHECK(files::without_ending("/home/me/cat.brushfire") == "/home/me/cat");
    CHECK(files::without_ending("/home/me/cat.bloodraw") == "/home/me/cat");
    CHECK(files::without_ending("/home/me/cat.jpg") == "/home/me/cat.jpg");
}

TEST_CASE("a locked layer comes back locked, and needs a new file only while there is one") {
    Drawing d = sample();
    CHECK(version_of(files::pack(d, {})) == 2);
    const uint64_t a = d.layers()[1].id, b = d.layers()[3].id;
    d.toggle_lock(a);
    d.toggle_lock(b);
    const Bytes packed = files::pack(d, {});
    CHECK(version_of(packed) == 4);
    Drawing back = files::unpack(packed).drawing;
    check_same(d, back);
    for (size_t i = 0; i < d.layers().size(); i++) {
        CHECK(back.layers()[i].locked == d.layers()[i].locked);
        CHECK(back.layers()[i].mix == Mix::Normal);
    }
    CHECK(back.references().empty());
    CHECK(fault([&] { files::unpack(std::span(packed).first(packed.size() - 1)); }) != "");
    files::Decoded i = files::decode_image(tiny_png(220, 40, 80, 255));
    d.add_reference("a.png", {{0, 0}, 9, 9}, i.image.w, i.image.h, i.image.pixels, i.raw);
    const Bytes both = files::pack(d, {});
    CHECK(files::unpack(both).drawing.references().size() == 1);
    for (size_t n = both.size() - 40; n < both.size(); n += 3) CHECK(fault([&] { files::unpack(std::span(both).first(n)); }) != "");
    d.toggle_lock(a);
    d.toggle_lock(b);
    CHECK(version_of(files::pack(d, {})) == 3);
}

TEST_CASE("a clipped layer comes back clipped, and an older app refuses the file instead of showing too much") {
    Drawing d = sample();
    d.choose(d.layers()[1].id);
    d.clip_layer(true);
    d.toggle_lock(d.layer().id);
    const Bytes packed = files::pack(d, {});
    CHECK(version_of(packed) == 5);
    Drawing back = files::unpack(packed).drawing;
    check_same(d, back);
    for (size_t i = 0; i < d.layers().size(); i++) CHECK(back.layers()[i].clipped == (i == 1));
    CHECK(back.layers()[1].locked);
    d.clip_layer(false);
    CHECK(version_of(files::pack(d, {})) == 4);
}
