// The keys that the app knows by a code. The others are the character that they write without Shift.
#pragma once

#include <cstdint>

namespace app {

struct Mods {
    bool ctrl = false, shift = false, alt = false;
};

// These are the codes that SDL has for them. From 0x40000000 on they are keys without a character, like Ctrl itself.
constexpr uint32_t KEY_BACKSPACE = 8, KEY_TAB = 9, KEY_ENTER = 13, KEY_ESCAPE = 27, KEY_SPACE = 32, KEY_DELETE = 127;
constexpr uint32_t KEY_NAMELESS = 0x40000000;
constexpr uint32_t KEY_F11 = 0x40000044, KEY_HOME = 0x4000004a, KEY_END = 0x4000004d, KEY_RIGHT = 0x4000004f, KEY_LEFT = 0x40000050;
constexpr uint32_t KEY_PAD_MINUS = 0x40000056, KEY_PAD_PLUS = 0x40000057;

}  // namespace app
