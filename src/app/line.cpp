#include "app/line.hpp"

#include <algorithm>

namespace app {

namespace {

constexpr int MOST_LETTERS = 80;

bool starts_letter(char c) { return (uint8_t(c) & 0xc0) != 0x80; }

}  // namespace

std::string quoted(const std::string& name) {
    constexpr size_t MOST = 48;
    size_t end = 0;
    while (end < name.size() && end < MOST) end = right_of(name, end);
    return "“" + name.substr(0, end) + (end < name.size() ? "…”" : "”");
}

std::string trimmed(const std::string& text) {
    constexpr const char* BLANKS = " \t\n\r\v\f";
    const size_t from = text.find_first_not_of(BLANKS);
    return from == std::string::npos ? "" : text.substr(from, text.find_last_not_of(BLANKS) + 1 - from);
}

size_t left_of(std::string_view text, size_t at) {
    if (at == 0) return 0;
    do at--;
    while (at > 0 && !starts_letter(text[at]));
    return at;
}

size_t right_of(std::string_view text, size_t at) {
    if (at >= text.size()) return text.size();
    do at++;
    while (at < text.size() && !starts_letter(text[at]));
    return at;
}

// Takes out what is between two places, or all of it if it is marked.
void Line::cut(size_t from, size_t to) {
    if (marked) from = 0, to = text.size();
    text.erase(from, to - from);
    go(from);
}

void Line::write(std::string_view more) {
    if (marked) cut(0, 0);
    auto letters = std::count_if(text.begin(), text.end(), starts_letter);
    for (size_t i = 0; i < more.size();) {
        const std::string_view letter = more.substr(i, right_of(more, i) - i);
        i += letter.size();
        if (uint8_t(letter[0]) < 32 || letter[0] == 127 || letters >= MOST_LETTERS) continue;
        text.insert(caret, letter);
        caret += letter.size();
        letters++;
    }
}

void Line::key(uint32_t key, Mods mods) {
    const size_t before = left_of(text, caret), after = right_of(text, caret);
    switch (key) {
        case KEY_BACKSPACE: cut(before, caret); break;
        case KEY_DELETE: cut(caret, after); break;
        case KEY_LEFT: go(marked ? 0 : before); break;
        case KEY_RIGHT: go(marked ? text.size() : after); break;
        case KEY_HOME: go(0); break;
        case KEY_END: go(text.size()); break;
        case 'a': marked = marked || mods.ctrl; break;
        default: break;
    }
}

void Line::go(size_t at) {
    caret = at;
    marked = false;
}

}  // namespace app
