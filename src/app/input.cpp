#include "app/input.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "paint/turns.hpp"

namespace app {

// The app knows some keys by SDL's codes, without knowing SDL.
static_assert(KEY_BACKSPACE == SDLK_BACKSPACE && KEY_TAB == SDLK_TAB && KEY_ENTER == SDLK_RETURN && KEY_ESCAPE == SDLK_ESCAPE);
static_assert(KEY_SPACE == SDLK_SPACE && KEY_DELETE == SDLK_DELETE && KEY_F11 == SDLK_F11 && KEY_HOME == SDLK_HOME && KEY_END == SDLK_END);
static_assert(KEY_RIGHT == SDLK_RIGHT && KEY_LEFT == SDLK_LEFT && KEY_PAD_MINUS == SDLK_KP_MINUS && KEY_PAD_PLUS == SDLK_KP_PLUS);

namespace {

Mods mods_of(SDL_Keymod bits) { return {(bits & SDL_KMOD_CTRL) != 0, (bits & SDL_KMOD_SHIFT) != 0, (bits & SDL_KMOD_ALT) != 0}; }

// What a key of the number pad means, if it does not write anything. Without Num Lock most of them move the caret.
uint32_t key_of(const SDL_KeyboardEvent& e) {
    if (e.key == SDLK_KP_ENTER) return KEY_ENTER;
    if (e.mod & SDL_KMOD_NUM) return e.key;
    switch (e.key) {
        case SDLK_KP_1: return KEY_END;
        case SDLK_KP_4: return KEY_LEFT;
        case SDLK_KP_6: return KEY_RIGHT;
        case SDLK_KP_7: return KEY_HOME;
        case SDLK_KP_PERIOD: return KEY_DELETE;
        default: return e.key;
    }
}

std::optional<Button> button_of(Uint8 n) {
    switch (n) {
        case SDL_BUTTON_LEFT: return Button::Left;
        case SDL_BUTTON_MIDDLE: return Button::Middle;
        case SDL_BUTTON_RIGHT: return Button::Right;
        default: return {};
    }
}

// What a switch on the side of the pen does. The third one turns the pen round instead.
std::optional<Button> switch_of(Uint8 n) {
    if (n == 1) return Button::Middle;
    if (n == 2) return Button::Pick;
    return {};
}

// What the tip of the pen does, which is up to the switches that are held.
Button tip_of(SDL_PenInputFlags state) {
    if (state & SDL_PEN_INPUT_BUTTON_1) return Button::Middle;
    return state & SDL_PEN_INPUT_BUTTON_2 ? Button::Pick : Button::Left;
}

constexpr int SILENT = 3;  // moves with the tip down
constexpr double DEGREE = std::numbers::pi / 180;

}  // namespace

std::vector<uint64_t> spread(std::vector<uint64_t> told, uint64_t before, uint64_t now) {
    for (auto at = told.begin(); at != told.end();) {
        const auto next = std::find_if(at, told.end(), [&](uint64_t t) { return t < now; });
        const bool ends = next == told.end();
        const uint64_t until = ends ? now : std::max(*next, before);
        const uint64_t steps = uint64_t(next - at) + (ends ? 0 : 1);
        for (uint64_t i = 1; at != next; i++) *at++ = before + (until - before) * i / steps;
        if (!ends) before = until, at++;
    }
    return told;
}

paint::Point Input::lean(SDL_PenID pen) const {
    const auto k = std::find_if(pens_.begin(), pens_.end(), [&](const Known& o) { return o.pen == pen; });
    if (k == pens_.end()) return {};
    return {std::tan(double(k->right) * DEGREE), std::tan(double(k->near) * DEGREE)};
}

float Input::tilt(SDL_PenID pen) const { return float(std::atan(paint::length(lean(pen))) / DEGREE); }

Input::Known& Input::known(SDL_PenID pen) {
    const auto k = std::find_if(pens_.begin(), pens_.end(), [&](const Known& o) { return o.pen == pen; });
    return k == pens_.end() ? pens_.emplace_back(Known{.pen = pen}) : *k;
}

Hand Input::hand_of(const Pen& pen) {
    const Known& k = known(pen.which);
    const bool eraser = (pen.state & (SDL_PEN_INPUT_ERASER_TIP | SDL_PEN_INPUT_BUTTON_3)) != 0;
    // SDL does not say whether a pen can tell its pressure, and on Wayland tells it only after the touch. One that is still
    // silent after a few moves cannot, and presses fully like a mouse.
    const bool full = !k.told_pressure && k.silent_moves >= SILENT;
    return {double(pen.x) * density, double(pen.y) * density, full ? std::nullopt : std::optional(pressure_), tilt(pen.which), eraser, pen.at_ns,
            float(paint::turns_of(lean(pen.which))), k.twist};
}

// The pen takes hold of something.
void Input::grab(App& a, Button button, const Pen& pen) {
    // A palm may be on the screen already. The pen goes before it.
    a.lose_hand();
    has_pen_ = true;
    grasp_ = button;
    pen_no_ = pen.which;
    a.press(button, hand_of(pen));
}

// The mouse, or a finger that plays one.
void Input::pass_mouse(App& a, const SDL_Event& e) {
    const bool moves = e.type == SDL_EVENT_MOUSE_MOTION;
    const bool is_finger = (moves ? e.motion.which : e.button.which) == SDL_TOUCH_MOUSEID;
    // A hand that draws with a pen may push the mouse, or rest on the screen.
    if (grasp_ || (a.is_holding() && is_finger != finger_)) return;
    const float x = moves ? e.motion.x : e.button.x, y = moves ? e.motion.y : e.button.y;
    const Hand hand{.x = double(x) * density, .y = double(y) * density, .at_ns = e.common.timestamp};
    if (moves) return a.follow(hand);
    auto button = button_of(e.button.button);
    if (!button) return;
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) return a.release(is_finger ? finger_as_ : *button, hand);
    if (is_finger && has_pen_) {
        a.follow(hand);
        if (!a.hover) button = Button::Middle;
    }
    finger_ = is_finger;
    if (is_finger) finger_as_ = *button;
    a.press(*button, hand);
}

void Input::pass_axis(App& a, const SDL_PenAxisEvent& e) {
    if (e.axis == SDL_PEN_AXIS_PRESSURE) {
        pressure_ = e.value;
        known(e.which).told_pressure = true;
        // While it touches, a pen that only presses harder has not moved, but it still paints.
        if (grasp_ == Button::Left) a.follow(hand_of(pen_of(e)));
    }
    Known& k = known(e.which);
    if (e.axis == SDL_PEN_AXIS_ROTATION) k.twist = e.value / 360;
    if (e.axis != SDL_PEN_AXIS_XTILT && e.axis != SDL_PEN_AXIS_YTILT) return;
    // Nothing is flatter than flat.
    (e.axis == SDL_PEN_AXIS_XTILT ? k.right : k.near) = std::clamp(e.value * tilt_unit, -89.0f, 89.0f);
}

void Input::pass(App& a, const SDL_Event& e) {
    switch (e.type) {
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: pass_mouse(a, e); break;
        case SDL_EVENT_MOUSE_WHEEL:
            // It goes to where the pointer was last. The place that the event tells is not always right.
            if (const auto p = a.pointer) a.wheel(double(e.wheel.x), double(e.wheel.y), {.x = p->x, .y = p->y, .at_ns = e.wheel.timestamp});
            break;
        case SDL_EVENT_KEY_DOWN: a.key(key_of(e.key), mods_of(e.key.mod), e.key.repeat); break;
        case SDL_EVENT_KEY_UP: a.key_up(e.key.key, mods_of(e.key.mod)); break;
        case SDL_EVENT_TEXT_INPUT:
            if (e.text.text) a.write(e.text.text);
            break;
        case SDL_EVENT_PEN_MOTION:
            if (!grasp_ && a.is_holding()) {
                // A pen that lies on the tablet does not take over from the mouse, but one that comes near does from a palm.
                if (!finger_) return;
                a.lose_hand();
            }
            if (grasp_ == Button::Left) known(e.pmotion.which).silent_moves++;
            a.follow(hand_of(pen_of(e.pmotion)));
            break;
        case SDL_EVENT_PEN_AXIS: pass_axis(a, e.paxis); break;
        case SDL_EVENT_PEN_PROXIMITY_IN: has_pen_ = true; break;
        case SDL_EVENT_PEN_DOWN:
            if (!grasp_) grab(a, tip_of(e.ptouch.pen_state), pen_of(e.ptouch));
            break;
        case SDL_EVENT_PEN_UP:
            if (grasp_ == Button::Left) known(e.ptouch.which).silent_moves = SILENT;  // a pen that can tell has told by now
            if (grasp_) a.release(*grasp_, hand_of(pen_of(e.ptouch)));
            grasp_.reset();
            pressure_ = 0;
            break;
        case SDL_EVENT_PEN_BUTTON_DOWN:
            // A switch that is pressed by accident while the pen paints does nothing.
            if (grasp_) break;
            if (const auto b = switch_of(e.pbutton.button)) grab(a, *b, pen_of(e.pbutton));
            else a.follow(hand_of(pen_of(e.pbutton)));
            break;
        case SDL_EVENT_PEN_BUTTON_UP:
            if (!grasp_) a.follow(hand_of(pen_of(e.pbutton)));
            else if (grasp_ == switch_of(e.pbutton.button)) {
                a.release(*grasp_, hand_of(pen_of(e.pbutton)));
                grasp_.reset();
            }
            break;
        case SDL_EVENT_PEN_PROXIMITY_OUT:
            // That one end of the pen is gone may be told after the other one is down.
            if (grasp_ && e.pproximity.which != pen_no_) break;
            // A tablet that is unplugged does not tell that the pen was lifted.
            if (grasp_) a.lose_hand();
            grasp_.reset();
            pressure_ = 0;
            a.leave_window();
            break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            if (!grasp_) a.leave_window();
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: a.lose_keys(); break;
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: a.leave_for(Next::Quit); break;
        default: break;
    }
}

}  // namespace app
