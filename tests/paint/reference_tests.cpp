// Reference images in the paint engine: how they are moved, hit, seen, and taken back.
#include "doctest.h"
#include "hands.hpp"

using namespace hands;

namespace {

uint64_t add_box(Drawing& d, const std::string& name, Pose pose, uint8_t r, uint8_t g, uint8_t b) {
    std::vector<uint8_t> px;
    for (int i = 0; i < 16 * 16; i++) px.insert(px.end(), {r, g, b, 255});
    return d.add_reference(name, pose, 16, 16, std::move(px), {});
}

constexpr Grip WHOLE{GripKind::Whole}, CORNER{GripKind::Edge, 0, 1, 1};

}  // namespace

TEST_CASE("reference images can be added, deleted, and undone") {
    Drawing d;
    const uint64_t one = add_box(d, "", {{100, 100}, 50, 40}, 255, 0, 0), two = add_box(d, "cat.png", {{300, 100}, 40, 40}, 0, 255, 0);
    REQUIRE(d.references().size() == 2);
    CHECK(d.references()[0].name == "Image 1");
    CHECK(d.references()[1].name == "cat.png");
    d.delete_reference(one);
    CHECK(d.references().size() == 1);
    CHECK(!d.reference(one));
    CHECK(d.reference(two));
    CHECK(d.undo());
    REQUIRE(d.references().size() == 2);
    CHECK(d.references()[0].id == one);
    CHECK(d.references()[0].name == "Image 1");
    CHECK(d.undo());
    CHECK(d.references().size() == 1);
    CHECK(!d.reference(two));
    CHECK(d.redo());
    CHECK(d.references().size() == 2);
    CHECK(d.reference(two));
}

TEST_CASE("reference transforms coalesce into one undo step and ignore no-ops") {
    Drawing d;
    const uint64_t id = add_box(d, "", {{200, 200}, 80, 60}, 10, 20, 30), state = d.history().state();
    const Pose start = d.references()[0].pose;
    // Dragging in several steps counts as one change.
    d.pose_reference(id, start.pulled(WHOLE, {200, 200}, {250, 210}, false, Sides::Stop));
    d.pose_reference(id, start.pulled(WHOLE, {200, 200}, {300, 240}, false, Sides::Stop));
    d.lift();
    CHECK(d.history().state() == state + 1);
    CHECK(d.references()[0].pose.mid == Point{300, 240});
    // Dragging back to the start leaves no extra undo step.
    const Pose there = d.references()[0].pose;
    d.pose_reference(id, {{400, 400}, there.w, there.h, there.turn});
    d.pose_reference(id, there);
    d.lift();
    CHECK(d.history().state() == state + 1);
    CHECK(d.undo());
    CHECK(d.references()[0].pose == start);
    // So does fading.
    d.fade_reference(id, 0.5f);
    d.fade_reference(id, 0.25f);
    d.lift();
    CHECK(d.undo());
    CHECK(d.references()[0].opacity == 1);
}

TEST_CASE("reference corner pull keeps proportions unless alter is set, and never collapses") {
    const Pose p{{100, 100}, 80, 40};
    const Pose grown = p.pulled(CORNER, {180, 140}, {260, 180}, false, Sides::Stop);
    CHECK(std::abs(grown.w / grown.h - 2) < 0.001);
    CHECK(grown.w > 110);
    // The opposite corner stays at (20, 60).
    const Point far = grown.at(-grown.w, -grown.h);
    CHECK(std::abs(far.x - 20) < 0.01);
    CHECK(std::abs(far.y - 60) < 0.01);
    const Pose stretched = p.pulled(CORNER, {180, 140}, {260, 140}, true, Sides::Stop);
    CHECK(std::abs(stretched.w - 120) < 0.01);
    CHECK(std::abs(stretched.h - 40) < 0.01);
    // Pulling past the opposite corner stops at the smallest size.
    const Pose tiny = p.pulled(CORNER, {180, 140}, {-200, -200}, false, Sides::Stop);
    CHECK(tiny.w >= 4);
    CHECK(tiny.h >= 4);
    const double steps = p.pulled({GripKind::Turn}, {100, 40}, {150, 60}, true, Sides::Stop).turn / STEP;
    CHECK(std::abs(steps - std::round(steps)) < 0.0001);
}

TEST_CASE("reference hit-test and seen_pixel respect visibility, opacity, and front/behind order") {
    Drawing d;
    const uint64_t back = add_box(d, "back", {{100, 100}, 50, 50}, 255, 0, 0);
    d.set_reference_above(back, false);
    const uint64_t front = add_box(d, "front", {{120, 100}, 50, 50}, 0, 255, 0);
    // Solid blue across both.
    stripe(d, {basic(Tool::Ink), 30, 1}, 0xff0000, 60, 160, 100);
    CHECK(d.reference_at({120, 100}) == front);
    CHECK(d.seen_pixel(120, 100) == 0xff00ff00);
    // Here only the one behind the paint is.
    CHECK(d.reference_at({65, 100}) == back);
    CHECK(d.seen_pixel(65, 100) == 0xffff0000);
    CHECK(d.seen_pixel(65, 130) == 0xff0000ff);
    CHECK(d.pixel(65, 130) == 0);
    // Hiding one is no step, but worth saving.
    const uint64_t state = d.history().state();
    const Mark before = d.mark();
    d.toggle_reference(front);
    CHECK(d.history().state() == state);
    CHECK(!(d.mark() == before));
    CHECK(d.seen_pixel(120, 100) == 0xffff0000);
    CHECK(d.reference_at({120, 100}) == back);
    CHECK(!d.reference_at({500, 500}));
    d.fade_reference(back, 0.5f);
    CHECK(d.seen_pixel(65, 130) == 0x80000080);
}

TEST_CASE("bounds ignores reference images while all_bounds includes visible ones") {
    Drawing d;
    const uint64_t id = add_box(d, "", {{500, 400}, 100, 50}, 200, 100, 50);
    CHECK(!d.bounds());
    CHECK(d.all_bounds() == Area{400, 350, 600, 450});
    d.toggle_reference(id);
    CHECK(!d.all_bounds());
}
