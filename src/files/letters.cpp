#include "files/letters.hpp"

#include <algorithm>

namespace files {

namespace {

constexpr size_t LONGEST_NAME = 200, LONGEST_NOTE = 4000;  // letters

std::string tidy(std::string_view text, size_t most, bool has_lines) {
    std::string out;
    size_t letters = 0;
    for (std::span<const uint8_t> s = bytes_of(text); !s.empty() && letters < most;) {
        const size_t n = letter(s);
        const bool is_line_end = has_lines && s[0] == '\n', is_control = s[0] < 0x20 || s[0] == 0x7f || (n == 2 && s[0] == 0xc2 && s[1] < 0xa0);
        if (!out.empty() || !(is_control || s[0] == ' ')) {
            if (is_control) out += is_line_end ? '\n' : ' ';
            else if (n == 0) out += "\ufffd";
            else out.append(s.begin(), s.begin() + std::ptrdiff_t(n));
            letters++;
        }
        s = s.subspan(std::max<size_t>(n, 1));
    }
    out.erase(out.find_last_not_of(" \n") + 1);
    return out;
}

}  // namespace

size_t letter(std::span<const uint8_t> s) {
    if (s.empty()) return 0;
    const uint8_t c = s[0];
    const size_t n = c < 0x80 ? 1 : c >= 0xc2 && c < 0xe0 ? 2 : c >= 0xe0 && c < 0xf0 ? 3 : c >= 0xf0 && c < 0xf5 ? 4 : 0;
    if (n == 0 || s.size() < n) return 0;
    for (size_t k = 1; k < n; k++)
        if ((s[k] & 0xc0) != 0x80) return 0;
    // Too long for what they say, halves of pairs, and beyond the last one.
    if ((c == 0xe0 && s[1] < 0xa0) || (c == 0xed && s[1] >= 0xa0) || (c == 0xf0 && s[1] < 0x90) || (c == 0xf4 && s[1] >= 0x90)) return 0;
    return n;
}

bool is_utf8(std::span<const uint8_t> s) {
    while (!s.empty()) {
        const size_t n = letter(s);
        if (n == 0) return false;
        s = s.subspan(n);
    }
    return true;
}

std::string as_utf8(std::span<const uint8_t> s) {
    std::string out;
    while (!s.empty()) {
        const size_t n = letter(s);
        if (n == 0) out += "\ufffd";
        else out.append(s.begin(), s.begin() + std::ptrdiff_t(n));
        s = s.subspan(std::max<size_t>(n, 1));
    }
    return out;
}

std::string as_name(std::string_view text) { return tidy(text, LONGEST_NAME, false); }
std::string as_note(std::string_view text) { return tidy(text, LONGEST_NOTE, true); }

void put_letter(std::string& to, uint32_t c) {
    if (c > 0x10ffff || (c >= 0xd800 && c < 0xe000)) c = 0xfffd;
    if (c < 0x80) {
        to += char(c);
        return;
    }
    const int more = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
    to += char((0xff00 >> (more + 1) & 0xff) | (c >> (6 * more)));
    for (int i = more - 1; i >= 0; i--) to += char(0x80 | (c >> (6 * i) & 0x3f));
}

}  // namespace files
