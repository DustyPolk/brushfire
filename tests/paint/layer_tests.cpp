// Whether the layers of a drawing add up to the right picture, and whether whatever is done to them can be undone.
#include <bit>
#include <map>

#include "doctest.h"
#include "hands.hpp"
#include "paint/pixels.hpp"

using namespace hands;

namespace {

// The names of the layers, from the lowest one up.
std::string names(const Drawing& d) {
    std::string out;
    for (const Layer& l : d.layers()) out += l.name + ";";
    return out;
}
uint64_t id_of(const Drawing& d, size_t i) { return d.layers()[i].id; }

// A red layer, a blue one that goes over a part of it, and a green one on top that is not over either.
Drawing three() {
    Drawing d;
    stripe(d, FULL, 0x0000ff, 50, 150, 100);
    d.add_layer();
    stripe(d, FULL, 0xff0000, 100, 200, 100);
    d.add_layer();
    stripe(d, FULL, 0x00ff00, 50, 200, 200);
    return d;
}
// The same with other opacities, each of them a step.
void fade(Drawing& d, size_t i, float opacity) {
    size_t at = d.at();
    d.choose(id_of(d, i));
    d.fade_layer(opacity);
    d.lift();
    d.choose(id_of(d, at));
}

}  // namespace

TEST_CASE("a new drawing has one layer, and the last layer stays") {
    Drawing d;
    CHECK(names(d) == "Layer 1;");
    CHECK(d.at() == 0);
    d.delete_layer(d.layer().id);
    d.merge_down();
    CHECK(names(d) == "Layer 1;");
    CHECK(!d.can_undo());
}

TEST_CASE("brushes and the eraser only touch the layer that is painted on") {
    Drawing d = three();
    d.choose(id_of(d, 1));
    // Wider than the paint, whose edge an eraser of its own width would only thin out.
    stripe(d, with(RUBBER, 50), 0, 0, 300, 100);
    stripe(d, with(RUBBER, 50), 0, 0, 300, 200);
    CHECK(d.layers()[0].sheet.pixel(125, 100) == 0xff0000ff);
    CHECK(d.layers()[1].sheet.count() == 0);
    CHECK(d.layers()[2].sheet.pixel(125, 200) == 0xff00ff00);
    // Where blue was rubbed out, the red under it is seen again.
    CHECK(d.pixel(125, 100) == 0xff0000ff);
    CHECK(d.pixel(180, 100) == 0);
}

TEST_CASE("the layer on top hides the ones under it, as well as it may") {
    Drawing d = three();
    uint64_t low = id_of(d, 0), mid = id_of(d, 1);
    CHECK(d.pixel(125, 100) == 0xffff0000);
    CHECK(d.pixel(75, 100) == 0xff0000ff);
    CHECK(d.pixel(125, 200) == 0xff00ff00);
    d.move_layer(low, 1);
    CHECK(d.pixel(125, 100) == 0xff0000ff);
    d.move_layer(low, 0);
    d.choose(mid);
    d.fade_layer(0.25f);
    CHECK(d.pixel(125, 100) == 0xff4000bf);
    CHECK(d.pixel(180, 100) == 0x40400000);
    d.toggle_layer(mid);
    CHECK(d.pixel(125, 100) == 0xff0000ff);
    CHECK(d.pixel(180, 100) == 0);
    d.fade_layer(0);
    d.toggle_layer(mid);
    CHECK(d.pixel(125, 100) == 0xff0000ff);
    CHECK(!d.layer().shows());
}

TEST_CASE("a tile of all layers together shows the same as they do pixel by pixel") {
    Drawing d = three();
    fade(d, 1, 0.4f);
    fade(d, 2, 0.7f);
    Pixels out(AREA, 0x12345678);
    CHECK(d.flatten(0, {0, 0}, out.data()));
    int unlike = 0;
    for (int y = 0; y < SIDE; y++)
        for (int x = 0; x < SIDE; x++) unlike += out[size_t(y * SIDE + x)] != d.pixel(x, y);
    CHECK(unlike == 0);
    Pixels old = out;
    CHECK(!d.flatten(0, {5, 5}, out.data()));
    CHECK(out == old);
    // From farther away there is half of each.
    CHECK(d.flatten(1, {0, 0}, out.data()));
    CHECK(out[50 * SIDE + 62] == d.pixel(125, 100));
}

TEST_CASE("everything that is seen is as big as the layers together, without the hidden ones") {
    Drawing d = three();
    CHECK(d.bounds() == Area{28, 78, 222, 222});
    d.toggle_layer(id_of(d, 2));
    CHECK(d.bounds() == Area{28, 78, 222, 122});
    d.toggle_layer(id_of(d, 0));
    CHECK(d.bounds() == Area{78, 78, 222, 122});
    d.toggle_layer(id_of(d, 1));
    CHECK(!d.bounds());
}

TEST_CASE("new layers go on top of the one that is painted on, with a name of their own") {
    Drawing d = three();
    d.choose(id_of(d, 0));
    d.add_layer();
    CHECK(names(d) == "Layer 1;Layer 4;Layer 2;Layer 3;");
    CHECK(d.at() == 1);
    d.delete_layer(id_of(d, 2));
    d.add_layer();
    CHECK(names(d) == "Layer 1;Layer 4;Layer 5;Layer 3;");
    CHECK(d.at() == 2);
}

TEST_CASE("after a layer is deleted, the one below it is painted on") {
    Drawing d = three();
    d.choose(id_of(d, 1));
    // Another one than that.
    d.delete_layer(id_of(d, 2));
    CHECK(names(d) == "Layer 1;Layer 2;");
    CHECK(d.at() == 1);
    d.delete_layer(id_of(d, 1));
    CHECK(names(d) == "Layer 1;");
    CHECK(d.at() == 0);
    CHECK(d.undo());
    CHECK(d.undo());
    CHECK(names(d) == "Layer 1;Layer 2;Layer 3;");
    CHECK(d.at() == 1);
    // There is none below the lowest one.
    d.choose(id_of(d, 0));
    d.delete_layer(id_of(d, 0));
    CHECK(names(d) == "Layer 2;Layer 3;");
    CHECK(d.at() == 0);
}

TEST_CASE("undoing goes back to the layer where the change was made") {
    Drawing d = three();
    uint64_t first = id_of(d, 0);
    d.choose(first);
    CHECK(d.undo());
    CHECK(d.at() == 2);
    CHECK(d.pixel(125, 200) == 0);
    CHECK(d.undo());
    CHECK(d.at() == 1);
    CHECK(d.layers().size() == 2);
    d.choose(first);
    CHECK(d.redo());
    CHECK(d.at() == 2);
    CHECK(d.layers().size() == 3);
    d.choose(first);
    CHECK(d.redo());
    CHECK(d.at() == 2);
    CHECK(d.pixel(125, 200) == 0xff00ff00);
}

TEST_CASE("what the hand goes on with is one step, and none if it ends where it began") {
    Drawing d = three();
    uint64_t id = id_of(d, 2), state = d.history().state();
    for (int i = 1; i <= 50; i++) d.fade_layer(1 - float(i) / 100);
    d.lift();
    CHECK(d.layer().opacity == 0.5f);
    d.fade_layer(0.4f);
    d.lift();
    CHECK(d.undo());
    CHECK(d.layer().opacity == 0.5f);
    CHECK(d.undo());
    CHECK(d.layer().opacity == 1);
    CHECK(d.history().state() == state);
    d.move_layer(id, 1);
    d.move_layer(id, 0);
    d.lift();
    CHECK(names(d) == "Layer 3;Layer 1;Layer 2;");
    CHECK(d.at() == 0);
    CHECK(d.undo());
    CHECK(names(d) == "Layer 1;Layer 2;Layer 3;");
    CHECK(d.at() == 2);
    CHECK(d.history().state() == state);
    d.move_layer(id, 0);
    d.move_layer(id, 2);
    d.fade_layer(0.3f);
    d.fade_layer(1);
    d.lift();
    CHECK(d.history().state() == state);
    // Nothing is left of a change that was only tried out.
    d.fade_layer(0.3f);
    d.fade_layer(1);
    d.lift();
    CHECK(d.history().state() == state);
}

TEST_CASE("hiding a layer is no step, but worth saving") {
    Drawing d = three();
    Mark before = d.mark();
    uint64_t id = id_of(d, 1);
    d.toggle_layer(id);
    CHECK(d.mark() != before);
    CHECK(d.undo());
    CHECK(!d.layers()[1].shown);
    CHECK(d.pixel(125, 200) == 0);
    CHECK(d.redo());
    d.toggle_layer(id);
    CHECK(d.mark() == before);
}

TEST_CASE("merging two layers leaves the picture as it was") {
    struct Pair { float low, top; };
    for (Pair w : {Pair{1, 1}, {1, 0.35f}, {0.6f, 1}, {0.45f, 0.8f}, {0, 0.5f}, {0.7f, 0}}) {
        Drawing d = three();
        fade(d, 1, w.low);
        fade(d, 2, w.top);
        // See-through paint of both, on the same places and on others.
        stripe(d, faint(FULL, 0.5f), 0x2080f0, 60, 500, 110);
        d.choose(id_of(d, 1));
        stripe(d, {basic(Tool::Air), 90, 0.8f, 0}, 0x10c040, 150, 200, 180);
        d.choose(id_of(d, 2));
        auto look = [&] {
            std::vector<uint32_t> out;
            for (int y = 60; y < 240; y++)
                for (int x = 20; x < 540; x++) out.push_back(on_paper(d.pixel(x, y)));
            return out;
        };
        auto before = look();
        uint64_t kept = d.history().kept();
        d.merge_down();
        CHECK(names(d) == "Layer 1;Layer 2;");
        CHECK(d.at() == 1);
        CHECK(d.layer().opacity == 1);
        auto merged = look();
        uint32_t most = 0;
        int twice = 0;
        for (size_t i = 0; i < before.size(); i++) {
            most = std::max(most, apart(before[i], merged[i]));
            twice += apart(before[i], merged[i]) > 1;
        }
        // Each layer is rounded by itself, so with one less a soft edge can differ by 2.
        CHECK(most <= 2);
        CHECK(twice <= 4);
        // Nothing is kept that nobody sees.
        for (Key k : d.layer().sheet.keys()) CHECK(!is_blank(d.layer().sheet.tile(0, k)->pixels));
        CHECK(d.undo());
        CHECK(names(d) == "Layer 1;Layer 2;Layer 3;");
        CHECK(d.at() == 2);
        CHECK(d.history().kept() == kept);
        CHECK(d.layers()[1].opacity == w.low);
        CHECK(d.layers()[2].opacity == w.top);
        CHECK((look() == before));
    }
}

TEST_CASE("layers only merge while both are seen, and never downwards from the lowest") {
    Drawing d = three();
    CHECK(d.can_merge());
    d.toggle_layer(id_of(d, 1));
    CHECK(!d.can_merge());
    d.merge_down();
    CHECK(d.layers().size() == 3);
    d.toggle_layer(id_of(d, 1));
    d.toggle_layer(id_of(d, 2));
    CHECK(!d.can_merge());
    d.choose(id_of(d, 1));
    CHECK(d.can_merge());
    d.choose(id_of(d, 0));
    CHECK(!d.can_merge());
}

TEST_CASE("a deleted layer takes up room for as long as it can come back") {
    Drawing d = three();
    uint64_t all = d.history().kept();
    d.delete_layer(id_of(d, 2));
    CHECK(d.history().kept() == all + 1);
    CHECK(d.undo());
    CHECK(d.history().kept() == all);
    while (d.undo()) {}
    CHECK(d.history().kept() == 0);
    CHECK(d.layers().size() == 1);
    CHECK(d.layer().sheet.count() == 0);
    while (d.redo()) {}
    CHECK(d.history().kept() == all + 1);
    CHECK(names(d) == "Layer 1;Layer 2;");
    CHECK(d.pixel(125, 100) == 0xffff0000);
}

TEST_CASE("changing the layers in the middle of a stroke keeps the stroke") {
    Drawing d = three();
    d.press(FULL, 0, 1, {60, 60, {}, 0, 1'000'000'000});
    d.follow({90, 60, {}, 0, 1'010'000'000});
    d.add_layer();
    CHECK(!d.is_drawing());
    CHECK(d.layers()[2].sheet.pixel(75, 60) == 0xff000000);
    CHECK(d.layers()[3].sheet.count() == 0);
    d.press(FULL, 0, 1, {60, 60, {}, 0, 1'000'000'000});
    d.move_layer(d.layer().id, 0);
    CHECK(!d.is_drawing());
    CHECK(d.at() == 0);
    CHECK(d.layers()[0].sheet.pixel(60, 60) == 0xff000000);
}

namespace {

// All of the drawing that a state stands for, boiled down to one number.
uint64_t print_all(const Drawing& d) {
    uint64_t h = 0;
    auto add = [&](uint64_t v) { h = (h ^ v) * 0x100000001b3u; };
    for (const Layer& l : d.layers()) {
        add(l.id);
        add(std::bit_cast<uint32_t>(l.opacity));
        add(l.mix == Mix::Multiply);
        add(l.clipped);
        for (char c : l.name) add(uint8_t(c));
        for (Key k : l.sheet.sorted_keys()) {
            add(uint32_t(k.x));
            add(uint32_t(k.y));
            const Pixels& px = l.sheet.tile(0, k)->pixels;
            // Some rows will do.
            for (size_t y = 3; y < SIDE; y += 9)
                for (size_t x = 0; x < SIDE; x++) add(px[y * SIDE + x]);
        }
    }
    return h;
}

// Numbers that look random but are the same every time.
struct Dice {
    uint64_t at;
    uint64_t roll(uint64_t sides) {
        at = at * 6364136223846793005u + 1442695040888963407u;
        return (at >> 33) % sides;
    }
};

}  // namespace

TEST_CASE("whatever is done, each state of the way back is one and the same drawing") {
    for (uint64_t seed = 1; seed <= 6; seed++) {
        Drawing d;
        Dice dice{seed * 977};
        std::map<uint64_t, uint64_t> seen = {{0, print_all(d)}};
        for (int turn = 0; turn < 120; turn++) {
            uint64_t any = id_of(d, dice.roll(d.layers().size()));
            switch (dice.roll(16)) {
                case 0: case 1: case 2: {
                    const Brush tools[] = {FULL, RUBBER, faint(FULL, 0.3f)};
                    double x = double(dice.roll(300));
                    Brush tool = tools[dice.roll(3)];
                    uint32_t color = uint32_t(dice.roll(0xffffff));
                    stripe(d, tool, color, x, x + 40, double(dice.roll(200)));
                    break;
                }
                case 3: case 4: if (d.layers().size() < 6) d.add_layer(); break;
                case 5: d.delete_layer(any); break;
                case 6: for (int i = 0; i < 3; i++) d.move_layer(any, dice.roll(7)); break;
                case 7: for (int i = 0; i < 3; i++) d.fade_layer(float(dice.roll(5)) / 4); break;
                case 8: d.rename_layer(any, "name " + std::to_string(dice.roll(4))); break;
                case 9: d.merge_down(); break;
                case 10: d.choose(any); break;
                case 11: d.toggle_layer(any); break;
                case 12: for (uint64_t n = dice.roll(6); n > 0; n--) d.undo(); break;
                case 13: d.mix_layer(dice.roll(2) == 0 ? Mix::Normal : Mix::Multiply); break;
                case 14: d.clip_layer(!d.layer().clipped); break;
                default: for (uint64_t n = dice.roll(6); n > 0; n--) d.redo();
            }
            d.lift();
            REQUIRE(d.at() < d.layers().size());
            uint64_t now = print_all(d);
            CHECK(seen.emplace(d.history().state(), now).first->second == now);
        }
        CHECK(seen.size() > 30);
        while (d.undo()) CHECK(seen.at(d.history().state()) == print_all(d));
        CHECK(d.history().state() == 0);
        CHECK(d.history().kept() == 0);
        CHECK(names(d) == "Layer 1;");
        while (d.redo()) CHECK(seen.at(d.history().state()) == print_all(d));
    }
}

// How see-through each pixel of a tile is.
static std::vector<uint32_t> alphas(const Drawing& d) {
    std::vector<uint32_t> out;
    if (const Tile* t = d.layer().sheet.tile(0, {0, 0}))
        for (uint32_t p : t->pixels) out.push_back(p >> 24);
    return out;
}

TEST_CASE("on a locked layer every brush changes the colour of what is there, and nothing else") {
    for (int i = 0; i < TOOLS; i++) {
        Tool tool = Tool(i);
        CAPTURE(basic(tool)->name);
        Drawing d;
        // Soft and hard edges, and paint that one sees through.
        for (int n = 0; n < 8; n++) stripe(d, {basic(Tool::Air), 60, 1, 0}, 0x0000ff, 60, 190, 100);
        stripe(d, faint(FULL, 0.7f), 0x00ff00, 60, 190, 180);
        auto before = alphas(d);
        uint32_t was = d.pixel(120, 100);
        d.toggle_lock(d.layer().id);
        for (double y : {90.0, 130.0, 175.0}) stripe(d, {basic(tool), 50, 0.9f, 0}, 0xff0000, 20, 700, y);
        CHECK((alphas(d) == before));
        CHECK(d.layer().sheet.count() == 1);
        if (tool == Tool::Eraser) {
            CHECK(d.pixel(120, 100) == was);
            CHECK(d.history().state() == 9);
        } else if (tool == Tool::Blend) {
            // It only mixes, and here that is one colour with nothing, or with itself.
            CHECK(d.pixel(120, 100) == was);
        } else {
            int blue = 0, strong = 0;
            for (int y = 50; y < 220; y++)
                for (int x = 20; x < 230; x++) {
                    uint32_t p = d.pixel(x, y), a = p >> 24;
                    // No part of a pixel is ever stronger than the pixel.
                    strong += (p & 255) > a || ((p >> 8) & 255) > a || ((p >> 16) & 255) > a;
                    blue += ((p >> 16) & 255) > 40;
                }
            CHECK(strong == 0);
            CHECK(blue > 2000);
            while (d.history().state() != 9) REQUIRE(d.undo());
            CHECK(d.pixel(120, 100) == was);
        }
    }
}

TEST_CASE("shapes keep to a locked layer too, and full paint takes on the whole colour") {
    Drawing d;
    stripe(d, FULL, 0x0000ff, 60, 190, 100);
    const auto before = alphas(d);
    d.toggle_lock(d.layer().id);
    d.begin_shape(Shape::line({0, 0}, {250, 200}, false), with(FULL, 12), 0xff0000, 1);
    d.settle();
    CHECK(d.pixel(125, 100) == 0xffff0000);
    CHECK(d.pixel(125, 86) == 0xff0000ff);
    CHECK((alphas(d) == before));
}

TEST_CASE("locking a layer is no step, but worth saving") {
    Drawing d = three();
    Mark before = d.mark();
    uint64_t id = id_of(d, 1);
    d.toggle_lock(id);
    CHECK(d.layers()[1].locked);
    CHECK(d.mark() != before);
    CHECK(d.at() == 2);
    CHECK(d.undo());
    CHECK(d.layers()[1].locked);
    CHECK(d.redo());
    d.toggle_lock(id);
    CHECK(d.mark() == before);
}

TEST_CASE("a layer that multiplies makes what is under it darker, and is itself where nothing is") {
    Drawing d;
    stripe(d, FULL, 0x4080ff, 50, 150, 100);
    d.add_layer();
    stripe(d, FULL, 0x80ff80, 100, 200, 100);
    d.mix_layer(Mix::Multiply);
    // 255 * 128, 128 * 255 and 64 * 128, each of them by 255.
    CHECK(d.pixel(125, 100) == 0xff208080);
    CHECK(d.pixel(75, 100) == 0xff4080ff);
    CHECK(d.pixel(180, 100) == 0xff80ff80);
    // White does nothing to it, and half of black makes it half as bright.
    d.fade_layer(0.5f);
    CHECK(d.pixel(125, 100) == 0xff3080c0);
    CHECK(d.undo());
    CHECK(d.undo());
    CHECK(d.layer().mix == Mix::Normal);
    CHECK(d.pixel(125, 100) == 0xff80ff80);
    CHECK(d.redo());
    CHECK(d.layer().mix == Mix::Multiply);
    uint64_t state = d.history().state();
    d.mix_layer(Mix::Multiply);
    CHECK(d.history().state() == state);
}

TEST_CASE("a tile, a pixel and merged layers agree where a layer multiplies") {
    // How the two layers mix, and whether the one below is solid where the other one is.
    struct Want { Mix low; bool solid; };
    for (Want w : {Want{Mix::Normal, true}, {Mix::Multiply, true}, {Mix::Multiply, false}}) {
        Drawing d;
        for (double y : {60.0, 95.0, 130.0, 165.0, 200.0}) stripe(d, with(FULL, 60), 0x90c0f0, 40, 240, y);
        d.add_layer();
        d.mix_layer(w.low);
        for (double y : {90.0, 120.0, 150.0}) stripe(d, w.solid ? FULL : faint(FULL, 0.6f), 0x30a0e0, 50, 230, y);
        d.add_layer();
        d.mix_layer(Mix::Multiply);
        stripe(d, {basic(Tool::Air), 70, 0.9f, 0}, 0xc04060, 80, 200, 120);
        stripe(d, faint(FULL, 0.5f), 0x2020ff, 90, 190, 110);
        d.fade_layer(0.8f);
        d.lift();
        Pixels out(AREA, 0);
        CHECK(d.flatten(0, {0, 0}, out.data()));
        int unlike = 0;
        for (int y = 0; y < SIDE; y++)
            for (int x = 0; x < SIDE; x++) unlike += out[size_t(y * SIDE + x)] != d.pixel(x, y);
        CHECK(unlike == 0);
        CHECK(d.can_merge());
        d.merge_down();
        CHECK(d.layers().size() == 2);
        CHECK(d.layer().mix == w.low);
        uint32_t most = 0;
        for (int y = 90; y < 150; y++)
            for (int x = 80; x < 200; x++) most = std::max(most, apart(out[size_t(y * SIDE + x)], d.pixel(x, y)));
        CHECK(most <= 2);
        CHECK(d.undo());
        CHECK(d.pixel(120, 120) == out[120 * SIDE + 120]);
    }
}

TEST_CASE("a normal layer does not become a part of one that multiplies") {
    Drawing d = three();
    d.choose(id_of(d, 1));
    d.mix_layer(Mix::Multiply);
    CHECK(d.can_merge());
    d.choose(id_of(d, 2));
    CHECK(!d.can_merge());
    d.mix_layer(Mix::Multiply);
    CHECK(d.can_merge());
}

// Clipping

namespace {

// Whether a tile of all layers together is what they are pixel by pixel.
int unlike_pixels(Drawing& d, Pixels& out) {
    out.assign(AREA, 0);
    d.flatten(0, {0, 0}, out.data());
    int n = 0;
    for (int y = 0; y < SIDE; y++)
        for (int x = 0; x < SIDE; x++) n += out[size_t(y * SIDE + x)] != d.pixel(x, y);
    return n;
}

// Red paper, a soft shape on it, and stripes that are clipped to the shape and go beyond it.
Drawing clipped() {
    Drawing d;
    for (double y : {60.0, 95.0, 130.0, 165.0, 200.0}) stripe(d, with(FULL, 60), RED, 40, 240, y);
    d.add_layer();
    for (int i = 0; i < 4; i++) stripe(d, {basic(Tool::Air), 90, 0.7f, 0}, 0x40c0f0, 100, 170, 130);
    d.add_layer();
    stripe(d, faint(FULL, 0.6f), 0xff2010, 20, 250, 120);
    d.clip_layer(true);
    return d;
}

}  // namespace

TEST_CASE("a clipped layer is only seen on the paint of the one below") {
    Drawing d;
    stripe(d, FULL, RED, 60, 120, 100);
    d.add_layer();
    stripe(d, FULL, 0x00ff00, 20, 230, 100);
    CHECK(d.pixel(200, 100) == 0xff00ff00);
    CHECK(d.bounds()->x1 > 230);
    d.clip_layer(true);
    CHECK(d.is_clipped(1));
    CHECK(d.pixel(90, 100) == 0xff00ff00);
    CHECK(d.pixel(200, 100) == 0);
    CHECK(d.bounds() == d.layers()[0].sheet.bounds());
    // The paint is still there, and comes back.
    CHECK(d.undo());
    CHECK(d.pixel(200, 100) == 0xff00ff00);
    CHECK(d.redo());
    CHECK(d.pixel(200, 100) == 0);
    // Where the base grows, more of it is seen. What the base has on top of it does not matter.
    d.choose(id_of(d, 0));
    stripe(d, FULL, RED, 180, 220, 100);
    CHECK(d.pixel(200, 100) == 0xff00ff00);
    // Without the base there is nothing to see.
    d.toggle_layer(id_of(d, 0));
    CHECK(d.pixel(90, 100) == 0);
    CHECK(!d.shows(1));
    CHECK(!d.bounds());
}

TEST_CASE("clipped layers and their base are as strong and mix as the base does") {
    for (Mix mix : {Mix::Normal, Mix::Multiply})
        for (Mix base_mix : {Mix::Normal, Mix::Multiply}) {
            Drawing d = clipped();
            d.mix_layer(mix);
            d.add_layer();
            stripe(d, faint(FULL, 0.4f), 0x20ff20, 20, 250, 150);
            d.clip_layer(true);
            d.choose(id_of(d, 1));
            d.mix_layer(base_mix);
            d.fade_layer(0.6f);
            d.lift();
            Pixels out;
            CHECK(unlike_pixels(d, out) == 0);
            // The same by hand: the base with the others on it as one layer, which is as see-through as the base.
            uint32_t most = 0;
            int other = 0;
            for (int y = 90; y < 180; y++)
                for (int x = 60; x < 220; x++) {
                    const auto& l = d.layers();
                    uint32_t p = atop(l[1].sheet.pixel(x, y), l[2].sheet.pixel(x, y), 1, mix == Mix::Multiply);
                    p = atop(p, l[3].sheet.pixel(x, y), 1, false);
                    other += (p >> 24) != (l[1].sheet.pixel(x, y) >> 24);
                    most = std::max(most, apart(over(l[0].sheet.pixel(x, y), p, 0.6f, base_mix == Mix::Multiply), d.pixel(x, y)));
                }
            CHECK(other == 0);
            CHECK(most == 0);
        }
}

TEST_CASE("the lowest layer cannot be clipped, and one that gets there shows all of itself") {
    Drawing d;
    d.clip_layer(true);
    CHECK(!d.layer().clipped);
    CHECK(!d.can_undo());
    d = clipped();
    d.move_layer(id_of(d, 2), 0);
    d.lift();
    CHECK(!d.is_clipped(0));
    CHECK(d.layers()[0].sheet.pixel(5, 120) == d.pixel(5, 120));
    CHECK(d.pixel(5, 120) != 0);
}

TEST_CASE("a new layer between a base and what is clipped to it does not come between them") {
    Drawing d = clipped();
    const uint32_t was = d.pixel(130, 120);
    d.choose(id_of(d, 1));
    d.add_layer();
    CHECK(d.at() == 2);
    CHECK(d.is_clipped(2));
    CHECK(d.pixel(130, 120) == was);
    // On top of all of them it is one of its own.
    d.choose(id_of(d, 3));
    d.add_layer();
    CHECK(!d.is_clipped(4));
}

TEST_CASE("merging with clipped layers leaves the picture as it was, or is not done") {
    for (Mix mix : {Mix::Normal, Mix::Multiply}) {
        Drawing d = clipped();
        d.mix_layer(mix);
        d.fade_layer(0.8f);
        d.lift();
        d.add_layer();
        stripe(d, faint(FULL, 0.4f), 0x20ff20, 20, 250, 150);
        // It would lose what is beside the base.
        CHECK(!d.can_merge());
        d.clip_layer(true);
        d.choose(id_of(d, 1));
        d.fade_layer(0.5f);
        d.lift();
        // The others would be seen on all of both then.
        CHECK(!d.can_merge());
        Pixels before, after;
        CHECK(unlike_pixels(d, before) == 0);
        d.choose(id_of(d, 2));
        CHECK(d.can_merge());
        d.merge_down();
        CHECK(d.layers().size() == 3);
        CHECK(d.layer().opacity == 0.5f);
        CHECK(unlike_pixels(d, after) == 0);
        uint32_t most = 0;
        for (size_t i = 0; i < before.size(); i++) most = std::max(most, apart(before[i], after[i]));
        CHECK(most <= 1);
        CHECK(d.undo());
        CHECK(unlike_pixels(d, after) == 0);
        CHECK(after == before);
        if (mix == Mix::Multiply) continue;
        // Two that are clipped to the same one.
        d.choose(id_of(d, 3));
        CHECK(d.can_merge());
        d.merge_down();
        CHECK(d.is_clipped(2));
        unlike_pixels(d, after);
        most = 0;
        for (size_t i = 0; i < before.size(); i++) most = std::max(most, apart(before[i], after[i]));
        CHECK(most <= 2);
    }
}

namespace {

// A layer that is full of one color on so many tiles each way.
Layer solid(int32_t x0, int32_t y0, int32_t side) {
    Layer l;
    for (int32_t y = 0; y < side; y++)
        for (int32_t x = 0; x < side; x++) l.sheet.exchange({x0 + x, y0 + y}, Pixels(AREA, 0xff0000ffu));
    return l;
}

}  // namespace

TEST_CASE("a slider that comes back to where it was takes away no way back or forth") {
    Drawing d;
    draw(d, MARKER, 0, 1.0f, {{0, 0}, {200, 0}});
    draw(d, MARKER, 0, 1.0f, {{0, 50}, {200, 50}});
    d.undo();
    const uint64_t state = d.history().state();
    d.fade_layer(0.5f);
    CHECK(!d.can_redo());
    d.fade_layer(1);
    d.lift();
    CHECK(d.history().state() == state);
    CHECK(d.redo());
    d.undo();
    // A wheel does not tell when it is done.
    d.fade_layer(0.5f);
    d.fade_layer(1);
    CHECK(d.can_redo());
    CHECK(d.redo());
    CHECK(d.can_undo());
    CHECK(!d.can_redo());
    d.undo();
    d.fade_layer(0.5f);  // but another opacity does
    d.lift();
    CHECK(!d.can_redo());
}

TEST_CASE("one slider after the other there and back takes away no way back or forth either") {
    Drawing d;
    const uint64_t image = d.add_reference("", {{0, 0}, 10, 10}, 2, 2, std::vector<uint8_t>(16, 200), {});
    d.add_layer();
    d.undo();
    d.fade_layer(0.5f);
    d.fade_layer(1);
    d.fade_reference(image, 0.5f);
    d.fade_reference(image, 1);
    CHECK(d.can_redo());
    CHECK(d.undo());
    CHECK(d.references().empty());
}

TEST_CASE("a layer that another one moves back to its place was moved all the same") {
    Drawing d;
    d.add_layer();
    const uint64_t low = d.layers()[0].id, high = d.layers()[1].id;
    d.move_layer(low, 1);
    d.move_layer(high, 1);
    CHECK(d.layers()[0].id == low);
    d.undo();
    CHECK(d.layers()[0].id == high);
    d.undo();
    CHECK(d.layers()[0].id == low);
    CHECK(d.layers().size() == 2);
}

TEST_CASE("a slider that comes back to where it was leaves a deleted layer to be brought back, however big") {
    std::vector<Layer> all(1);
    all.push_back(solid(0, 0, 33));
    Drawing d(std::move(all), 1);
    d.delete_layer(d.layer().id);
    d.fade_layer(0.5f);
    d.fade_layer(1);
    d.lift();
    CHECK(d.undo());
    CHECK(d.layers().size() == 2);
}
