// Reference images in the window: pasting, moving, taking up their colors, their panel, and links from the clipboard.
#include <cmath>

#include "app/acting.hpp"
#include "app/links.hpp"

using namespace app;

namespace {

uint64_t paste_box(App& a, const std::string& name, uint32_t w, uint32_t h, uint8_t r, uint8_t g, uint8_t b) {
    std::vector<uint8_t> pixels;
    for (size_t i = 0; i < size_t(w) * h; i++) pixels.insert(pixels.end(), {r, g, b, 255});
    a.place_reference(name, w, h, std::move(pixels), {});
    REQUIRE(a.selected_ref);
    return *a.selected_ref;
}

const paint::Reference& ref(const App& a, size_t i = 0) { return a.drawing.references()[i]; }

}  // namespace

TEST_CASE("pasting places and selects a reference image, opens the panel, and scales large ones to fit") {
    App a = small();
    CHECK(!a.frame(Panel::Refs));
    with_ctrl(a, 'v');
    CHECK(a.wish == Wish::Paste);
    a.wish = Wish::Nothing;
    a.key('v', {.ctrl = true, .shift = true}, false);
    CHECK(a.wish == Wish::AddRef);
    a.wish = Wish::Nothing;
    // A small one keeps its size, in the middle of what is seen of the canvas.
    paste_box(a, "", 200, 100, 220, 40, 40);
    CHECK(a.frame(Panel::Refs));
    const paint::Pose first = ref(a).pose;
    CHECK(std::abs(first.w - 100) < 0.01);
    CHECK(std::abs(first.h - 50) < 0.01);
    CHECK(std::abs(first.mid.x - 640) < 0.5);
    CHECK(std::abs(first.mid.y - 424) < 0.5);
    CHECK(a.handles().size() == 9);
    CHECK(a.handle_box());
    // One that is too large gets smaller, and keeps its form.
    const uint64_t id = paste_box(a, "huge.png", 4000, 2000, 40, 220, 40);
    CHECK(ref(a, 1).id == id);
    const paint::Pose second = ref(a, 1).pose;
    CHECK(second.w * 2 <= a.w * 0.66);
    CHECK(second.h * 2 <= (a.h - BAR_H) * 0.66);
    CHECK(std::abs(second.w / second.h - 2) < 0.01);
}

TEST_CASE("selected reference drags directly, resizes by handles, and clicking outside paints next to it") {
    App a = small();
    const uint64_t id = paste_box(a, "", 160, 120, 200, 50, 50);
    const paint::Pose start = ref(a).pose;
    a.follow(hand(start.mid.x, start.mid.y, 0));
    CHECK(a.cursor() == Cursor::Move);
    CHECK(!a.ring());
    drag(a, start.mid.x, start.mid.y, start.mid.x - 200, start.mid.y);
    const paint::Pose moved = ref(a).pose;
    CHECK(std::abs(moved.mid.x - (start.mid.x - 200)) < 0.5);
    CHECK(is_clean(a));
    // A corner makes it larger in both ways.
    const auto c = handle(a, {.kind = paint::GripKind::Edge, .x = 1, .y = 1});
    drag(a, c.x, c.y, c.x + 80, c.y + 60);
    const paint::Pose resized = ref(a).pose;
    CHECK(resized.w > moved.w + 30);
    CHECK(std::abs(resized.w / resized.h - moved.w / moved.h) < 0.01);
    // A press beside it lets go of it, and paints at once.
    drag(a, 750, 300, 850, 300);
    CHECK(!a.selected_ref);
    CHECK(alpha_at(a, 800, 300) == 255);
    // From then on the hand paints over it, and does not move it.
    const paint::Pose before = ref(a).pose;
    const auto [x, y] = before.mid;
    drag(a, x - 20, y, x + 20, y);
    CHECK((ref(a).pose == before));
    CHECK(alpha_at(a, int64_t(x), int64_t(y)) == 255);
    // With Ctrl it is taken hold of again.
    a.key(KEY_CTRL, {.ctrl = true}, false);
    drag(a, x, y, x + 50, y + 30);
    a.key_up(KEY_CTRL, {});
    CHECK(a.selected_ref == id);
    CHECK(std::abs(ref(a).pose.mid.x - (x + 50)) < 0.5);
}

TEST_CASE("eyedropper samples colors from reference images and delete removes with undo") {
    App a = small();
    const uint64_t id = paste_box(a, "", 160, 160, 0x20, 0x80, 0xe0);
    const paint::Point mid = ref(a).pose.mid;
    a.key(KEY_ALT, {.alt = true}, false);
    click(a, mid.x, mid.y);
    a.key_up(KEY_ALT, {});
    CHECK(a.color.rgb() == 0x2080e0);
    plain(a, KEY_DELETE);
    CHECK(a.drawing.references().empty());
    CHECK(!a.selected_ref);
    CHECK(says(a, "Deleted “Image 1”"));
    with_ctrl(a, 'z');
    CHECK(a.drawing.references().size() == 1);
    CHECK(ref(a).id == id);
}

TEST_CASE("the references panel controls visibility, opacity, behind order, and closing respects dismissal") {
    App a = small();
    const uint64_t id = paste_box(a, "", 160, 120, 255, 0, 0);
    click_on(a, Panel::Refs, {What::RefFade});
    CHECK(ref(a).opacity == 0.5f);
    CHECK(ref(a).above);
    click_on(a, Panel::Refs, {What::RefOrder});
    CHECK(!ref(a).above);
    click_on(a, Panel::Refs, {What::RefEye, id});
    CHECK(!ref(a).shown);
    click_on(a, Panel::Refs, {What::RefEye, id});
    CHECK(ref(a).shown);
    // Once it was closed by hand, another image does not open the panel again.
    click_on(a, Panel::Refs, Spot::close(Panel::Refs));
    CHECK(!a.frame(Panel::Refs));
    paste_box(a, "", 100, 100, 0, 255, 0);
    CHECK(!a.frame(Panel::Refs));
    plain(a, 'v');
    CHECK(a.frame(Panel::Refs));
}

TEST_CASE("clipboard uri list parsing decodes file paths and percent escapes") {
    const auto paths = paths_in("# comment\r\nfile:///home/someone/My%20Refs/cat%231.png\r\nfile://localhost/tmp/dog.jpg\r\n/tmp/plain.webp\r\nnot-a-path\r\n");
    CHECK((paths == std::vector<std::string>{"/home/someone/My Refs/cat#1.png", "/tmp/dog.jpg", "/tmp/plain.webp"}));
    // The last line may have no end, and what looks like a letter in digits may be none.
    CHECK((paths_in("file:///a%2") == std::vector<std::string>{"/a%2"}));
    CHECK((paths_in("file:///a%zz%41") == std::vector<std::string>{"/a%zzA"}));
    CHECK(paths_in("file://elsewhere/a.png\n\n").empty());
}

TEST_CASE("an image that is pasted into a turned view is upright on the screen") {
    for (bool flip : {false, true}) {
        App a = small();
        if (flip) plain(a, 'h');
        plain(a, '.');
        paste_box(a, "", 200, 100, 220, 40, 40);
        const auto box = a.handle_box();
        REQUIRE(box);
        const auto& b = *box;
        // Its upper side goes across, and it is above the lower one.
        CHECK(std::abs(b[0].y - b[1].y) < 0.001);
        CHECK(std::abs(b[0].x - b[1].x) > 199);
        CHECK(b[2].y - b[1].y > 99);
    }
}
