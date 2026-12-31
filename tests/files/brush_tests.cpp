// Our own brush files: that brushes come back as they were, and that no broken file does harm.
#include <zlib.h>

#include <chrono>
#include <ctime>
#include <random>

#include "brush_samples.hpp"
#include "doctest.h"
#include "files/json.hpp"
#include "files/zip.hpp"
#include "paint/crew.hpp"
#include "samples.hpp"

using namespace files;
using namespace brush_samples;
using paint::Recipe;
using samples::fault;

namespace {

void check_same(const Box& a, const Box& b) {
    CHECK(a.name == b.name);
    REQUIRE(a.brushes.size() == b.brushes.size());
    for (size_t i = 0; i < a.brushes.size(); i++) {
        const Kept &x = a.brushes[i], &y = b.brushes[i];
        CHECK((x.recipe == y.recipe));
        CHECK((x.origin == y.origin));
        if (x.recipe.tip && y.recipe.tip) CHECK(x.recipe.tip->name() == y.recipe.tip->name());
    }
}

// A file whose list of brushes is this text, with these pictures.
Bytes file_of(const std::string& list, std::vector<Part> pictures = {}) {
    pictures.insert(pictures.begin(), {"brushes.json", {list.begin(), list.end()}});
    return zip(pictures);
}

Box one(const std::string& brush) { return unpack_brushes(file_of(R"({"brushfire": 1, "brushes": [)" + brush + "]}")); }

Bytes small_file() {
    Recipe r = named("Ink");
    r.spacing = 0.5f;
    r.tip = dots(12, 9, "Dots");
    r.grain = dots(8, 8, "Grit");
    return pack_brushes({"Inks", {{r, {}}}, {}});
}

}  // namespace

TEST_CASE("whatever brushes are put into a file come out again") {
    std::mt19937 random(11);
    for (int i = 0; i < 200; i++) {
        CAPTURE(i);
        Box box{i % 3 ? "A set “quoted” 😀" : "", {}, {}};
        for (unsigned n = 1 + random() % 3; n > 0; n--) box.brushes.push_back(any_kept(random));
        const Box back = unpack_brushes(pack_brushes(box));
        CHECK(back.left_out.empty());
        check_same(box, back);
    }
}

TEST_CASE("whatever texts are in a file, they come out short enough to read, and can be written and read again") {
    const std::vector<std::string> odd{"\b", "\"", "\\", "\n", "\x7f", "\xc2\x85", "ä", "😀", "\xff", " x", "x ", "\xed\xa0\x80"};
    for (const std::string& piece : odd) {
        CAPTURE(piece);
        std::string text = "Ink";
        while (text.size() < 100'000) text += piece;
        Recipe r = named(text);
        r.maker = r.note = text;
        r.tip = dots(3, 3, text);
        r.grain = dots(4, 4, text);
        Recipe first = r;
        first.second = std::make_shared<const Recipe>(r);
        const Box box = unpack_brushes(pack_brushes({text, {{r, first}}, {}}));
        const Recipe& back = box.brushes[0].recipe;
        const std::vector<std::string> names{box.name, back.name, back.maker, back.tip->name(), back.grain->name()};
        for (const std::string& name : names) {
            CHECK(name.starts_with("Ink"));
            CHECK(name.size() <= 800);
            CHECK(std::none_of(name.begin(), name.end(), [](char c) { return (c >= 0 && c < ' ') || c == '\x7f'; }));
        }
        CHECK(back.note.size() <= 16'000);
        CHECK(back.note.find('\b') == std::string::npos);
        check_same(box, unpack_brushes(pack_brushes(box)));
    }
}

TEST_CASE("a file full of the longest texts that are read can be written and read again") {
    const auto text = [](int letters) {
        std::string out;
        for (int i = 0; i < letters; i++) out += "😀";
        return out;
    };
    std::mt19937 random(5);
    Recipe r = any_recipe(random, false);
    r.name = r.maker = text(200);
    r.note = text(4000);
    r.tip = r.grain = dots(1, 1, text(200));
    r.second = std::make_shared<const Recipe>(r);
    const Box box{text(200), std::vector<Kept>(512, {r, r}), {}};
    check_same(box, unpack_brushes(pack_brushes(box)));
}

TEST_CASE("a second brush has none of its own, whatever a file says") {
    std::string brush = "{}";
    for (int i = 0; i < 60; i++) brush = R"({"second": )" + brush + "}";
    const Box box = one(brush);
    REQUIRE(box.brushes[0].recipe.second);
    CHECK(!box.brushes[0].recipe.second->second);
    // Once it is changed, it is what "Reset" leads back to, and lies one level deeper.
    CHECK_NOTHROW(unpack_brushes(pack_brushes({"", {{named("Changed"), box.brushes[0].recipe}}, {}})));
}

TEST_CASE("only what is not as in a new brush is written down") {
    Recipe r;
    r.spacing = 0.07f;
    r.sprays = true;
    r.count = 3;
    r.glaze = paint::Glaze::Intense;
    const Bytes file = pack_brushes({"", {{r, {}}}, {}});
    const Zip z(file);
    CHECK(z.names() == std::vector<std::string>{"brushes.json"});
    const Bytes text = z.read("brushes.json", 10'000);
    const Json all = parse_json({reinterpret_cast<const char*>(text.data()), text.size()});
    CHECK(!all.at("set"));
    const Json& brush = (*all.at("brushes")->as<Json::List>())[0];
    CHECK(brush.as<Json::Object>()->size() == 2);  // name and settings
    CHECK(write_json(*brush.at("settings")) == "{\n  \"spacing\": 0.07,\n  \"sprays\": true,\n  \"count\": 3,\n  \"glaze\": \"intense glaze\"\n}\n");
}

TEST_CASE("a picture that two brushes share is written once") {
    Recipe a = named("A"), b = named("B");
    a.tip = dots(32, 32, "Dots");
    b.tip = dots(32, 32, "Dots");
    b.grain = a.tip;
    const Bytes file = pack_brushes({"", {{a, {}}, {b, a}}, {}});
    CHECK(Zip(file).names() == std::vector<std::string>{"brushes.json", "pictures/0.png"});
    const Box back = unpack_brushes(file);
    CHECK(back.brushes[0].recipe.tip.get() == back.brushes[1].recipe.grain.get());
}

TEST_CASE("a file is the same, whether threads share the work or one does all of it") {
    Box box;
    for (int i = 0; i < 6; i++) {
        box.brushes.push_back({named("Ink " + std::to_string(i)), {}});
        box.brushes.back().recipe.tip = dots(700 + 90 * i, 650, "Dots", unsigned(i));
        box.brushes.back().recipe.grain = dots(256 << i % 3, 1024, "Grit", unsigned(i % 4));
    }
    const Bytes together = pack_brushes(box);
    std::vector<Bytes> alone(2);  // a part of a work that is shared out does its own work alone
    paint::share_out(alone.size(), [&](size_t i) { alone[i] = pack_brushes(box); });
    CHECK((alone[0] == together));
    CHECK((alone[1] == together));
    check_same(box, unpack_brushes(together));
}

TEST_CASE("it does not take many times as long to pack a grain as to unpack it") {
    // Noise of a few shades repeats itself all the time, but never for long. Whoever looks for that finds next to nothing.
    Box box;
    for (unsigned i = 0; i < 4; i++) {
        std::vector<uint8_t> px = dots(1024, 1024, "Paper", i)->pixels();
        for (uint8_t& p : px) p = uint8_t(p % 8 * 255 / 8);
        box.brushes.push_back({});
        box.brushes.back().recipe.grain = std::make_shared<const paint::Gray>(1024, 1024, std::move(px), "Paper");
    }
    const auto seconds = [](const auto& work) {  // of the processor, whatever else it does
        const std::clock_t from = std::clock();
        work();
        return double(std::clock() - from) / CLOCKS_PER_SEC;
    };
    Bytes file;
    const double packing = seconds([&] { file = pack_brushes(box); }), unpacking = seconds([&] { check_same(box, unpack_brushes(file)); });
    CHECK(packing < 12 * unpacking);
}

TEST_CASE("every shade of a picture comes back") {
    std::vector<uint8_t> px(256);
    for (size_t i = 0; i < px.size(); i++) px[i] = uint8_t(i);
    Recipe r = named("Ramp");
    r.tip = std::make_shared<const paint::Gray>(256, 1, px, "Ramp");
    CHECK(unpack_brushes(pack_brushes({"", {{r, {}}}, {}})).brushes[0].recipe.tip->pixels() == px);
}

TEST_CASE("numbers beyond their limits are taken to them, and what is not known is passed over") {
    const Box box = one(R"({"name": "Odd", "shine": 3, "settings": {"spacing": 900, "size": -4, "count": 2.6, "angle": 1e300,
                            "glaze": "a glaze of tomorrow", "grain_cut": "screen", "sprays": "yes", "sparkle": 1, "roundness": "flat"}})");
    const Recipe& r = box.brushes[0].recipe;
    CHECK(r.name == "Odd");
    CHECK(r.spacing == 3);
    CHECK(r.size == 1);
    CHECK(r.count == 3);
    CHECK(r.angle == 180);
    CHECK(r.glaze == paint::Glaze::Uniform);
    CHECK(r.grain_cut == paint::Cut::Screen);
    CHECK(!r.sprays);
    CHECK(r.roundness == 1);
}

TEST_CASE("the end of a slider does not come before its beginning") {
    const Recipe r = one(R"({"settings": {"most_size": 10, "least_size": 300, "least_opacity": 0.8, "most_opacity": 0.3}})").brushes[0].recipe;
    CHECK(r.least_size == 300);
    CHECK(r.most_size == 300);
    CHECK(r.least_opacity == 0.8f);
    CHECK(r.most_opacity == 0.8f);
}

TEST_CASE("a picture that is not there is said, and the brush comes without it") {
    const Box box = one(R"({"name": "Ink", "tip": {"file": "pictures/7.png"}, "grain": {"file": "brushes.json"}})");
    CHECK(!box.brushes[0].recipe.tip);
    CHECK(!box.brushes[0].recipe.grain);
    CHECK(box.left_out == std::vector<std::string>{"The tip of “Ink” is missing", "The grain of “Ink” could not be read"});
}

TEST_CASE("a picture that is too big for a brush gets smaller") {
    const Bytes png = encode_gray_png(3000, 30, Bytes(90'000, 200));
    const Box box = unpack_brushes(file_of(R"({"brushfire": 1, "brushes": [{"tip": {"file": "p"}}]})", {{"p", png}}));
    CHECK(box.brushes[0].recipe.tip->w() == 2048);
}

TEST_CASE("a picture that claims to be huge is not given room") {
    Bytes png = encode_gray_png(4, 4, Bytes(16, 200));
    for (size_t at : {16u, 20u}) png[at] = 0, png[at + 1] = 0x10, png[at + 2] = 0, png[at + 3] = 0;  // a million on each side
    const Box box = unpack_brushes(file_of(R"({"brushfire": 1, "brushes": [{"name": "Big", "tip": {"file": "p"}}]})", {{"p", png}}));
    CHECK(box.left_out == std::vector<std::string>{"The tip of “Big” could not be read"});
}

TEST_CASE("pictures that would take more than 512 MB are refused") {
    std::string list;
    for (int i = 0; i < 130; i++) list += std::string(i ? "," : "") + R"({"tip": {"file": "p", "name": ")" + std::to_string(i) + "\"}}";
    const Bytes png = encode_gray_png(2048, 2048, Bytes(2048 * 2048, 0));
    CHECK(fault([&] { unpack_brushes(file_of(R"({"brushfire": 1, "brushes": [)" + list + "]}", {{"p", png}})); }) == "its pictures are too big");
}

TEST_CASE("a picture is unpacked once, however many names it goes by") {
    // One pixel, and 60 MB that nobody needs. The ZIP file makes them small.
    Bytes png = encode_gray_png(1, 1, Bytes{200}), ballast{'z', 'z', 'Z', 'z'};
    ballast.resize(60 << 20);
    const uint32_t size = uint32_t(ballast.size() - 4), sum = uint32_t(crc32_z(0, ballast.data(), ballast.size()));
    for (int i = 0; i < 4; i++) ballast.insert(ballast.begin() + i, uint8_t(size >> (24 - 8 * i))), ballast.push_back(uint8_t(sum >> (24 - 8 * i)));
    png.insert(png.begin() + 33, ballast.begin(), ballast.end());  // behind the size of the picture
    std::string list;
    for (int i = 0; i < 500; i++) list += std::string(i ? "," : "") + R"({"tip": {"file": "p", "name": ")" + std::to_string(i) + "\"}}";
    const auto start = std::chrono::steady_clock::now();
    const Box box = unpack_brushes(file_of(R"({"brushfire": 1, "brushes": [)" + list + "]}", {{"p", png}}));
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(20));
    CHECK(box.brushes[499].recipe.tip->name() == "499");
    CHECK(box.brushes[499].recipe.tip->pixels() == Bytes{200});
}

TEST_CASE("a small file cannot keep the program busy with many pictures that break off") {
    Bytes png = encode_gray_png(4, 4, Bytes(16, 200));
    for (size_t at : {16u, 20u}) png[at] = 0, png[at + 1] = 0, png[at + 2] = 0x20, png[at + 3] = 0;  // 8192 on each side
    std::string list;
    std::vector<Part> pictures;
    for (int i = 0; i < 100; i++) {
        pictures.push_back({std::to_string(i), png});
        list += std::string(i ? "," : "") + R"({"tip": {"file": ")" + std::to_string(i) + "\"}}";
    }
    CHECK(fault([&] { unpack_brushes(file_of(R"({"brushfire": 1, "brushes": [)" + list + "]}", pictures)); }) == "its pictures are too big");
}

TEST_CASE("a file that is not one of ours is refused with a reason") {
    CHECK(fault([] { unpack_brushes(Bytes(100, 7)); }) == "it is not a Brushfire brush file");
    CHECK(fault([] { unpack_brushes(zip({{"other", {1}}})); }) == "it is not a Brushfire brush file");
    CHECK(fault([] { unpack_brushes(file_of("{}")); }) == "it is not a Brushfire brush file");
    CHECK(fault([] { unpack_brushes(file_of(R"({"brushfire": 2, "brushes": []})")); }) == "it was made by a newer version of Brushfire");
    CHECK(fault([] { unpack_brushes(file_of(R"({"brushfire": 1, "brushes": []})")); }) == "there is no brush in it");
    CHECK(fault([] { unpack_brushes(file_of(R"({"brushfire": 1, "brushes": [3]})")); }) == "it is damaged");
    CHECK(fault([] { unpack_brushes(file_of(R"({"brushfire": 1})")); }) == "it is damaged");
    std::string many = "{}";
    for (int i = 0; i < 512; i++) many += ",{}";
    CHECK(fault([&] { one(many); }) == "it has more than 512 brushes");
}

TEST_CASE("more brushes than a file may have are not written") {
    CHECK_THROWS_AS(pack_brushes({"", std::vector<Kept>(513), {}}), BadFile);
}

TEST_CASE("a file that was cut off or changed is refused or read, and soon") {
    const Bytes whole = small_file();
    const auto start = std::chrono::steady_clock::now();
    const auto try_open = [](const Bytes& bytes) {
        try {
            const Box box = open_brushes(bytes, "bad");
            CHECK(!box.brushes.empty());
        } catch (const BadFile& bad) { CHECK(std::string(bad.what()) != ""); }
    };
    for (size_t n = 0; n < whole.size(); n++) {
        const Bytes cut(whole.begin(), whole.begin() + long(n));
        CHECK_THROWS_AS(open_brushes(cut, "cut"), BadFile);
    }
    std::mt19937 random(9);
    for (size_t at = 0; at < whole.size(); at++) {
        Bytes bad = whole;
        bad[at] = uint8_t(bad[at] ^ (1u << random() % 8));
        try_open(bad);
        bad[at] = 0xff;
        try_open(bad);
    }
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(60));
}

TEST_CASE("a picture opens as a brush that stamps it, named after the file") {
    Bytes px;
    for (int y = 0; y < 20; y++)
        for (int x = 0; x < 20; x++) {
            const uint8_t v = x >= 5 && x < 15 && y >= 8 && y < 12 ? 0 : 255;
            px.insert(px.end(), {v, v, v, 255});
        }
    const Box box = open_brushes(encode_png(20, 20, px), "Leaf\n");
    REQUIRE(box.brushes.size() == 1);
    const Recipe& r = box.brushes[0].recipe;
    CHECK(box.name == "");
    CHECK(r.name == "Leaf");
    CHECK(r.spacing == 0.1f);
    CHECK(r.mouse_pressure == 1);  // as in any new brush
    CHECK(r.tip->w() == 12);
    CHECK(r.tip->h() == 6);
}

TEST_CASE("a brush of our own makes up pressure for a mouse only if it says so") {
    Recipe r = named("Ink");
    r.pressure_size = 0.5f;
    for (float much : {0.0f, 0.5f}) {
        r.mouse_pressure = much;
        CHECK(open_brushes(pack_brushes({"", {{r, {}}}, {}}), "Ink").brushes.at(0).recipe.mouse_pressure == much);
    }
}

TEST_CASE("a brush file is loaded by its path, and other things are told what they are not") {
    samples::Folder folder;
    write_private(folder / "a.firebrush", small_file());
    CHECK(load_brushes(folder / "a.firebrush").name == "Inks");
    write_private(folder / "notes.txt", Bytes(40, 'x'));
    CHECK(fault([&] { load_brushes(folder / "notes.txt"); }) == "it is neither a brush file nor a PNG, JPEG, WebP, BMP, or GIF picture");
    CHECK_THROWS_AS(load_brushes(folder / "none.firebrush"), BadFile);
}
