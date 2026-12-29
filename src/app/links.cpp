#include "app/links.hpp"

#include <optional>

namespace app {

namespace {

std::optional<int> hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return {};
}

// Links write some letters as a % and two digits.
std::string decoded(std::string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) {
            const auto high = hex(s[i + 1]), low = hex(s[i + 2]);
            if (high && low) {
                out.push_back(char(*high << 4 | *low));
                i += 2;
                continue;
            }
        }
        out.push_back(s[i]);
    }
    return out;
}

}  // namespace

std::vector<std::string> paths_in(std::string_view text) {
    std::vector<std::string> out;
    while (!text.empty()) {
        const size_t end = std::min(text.find('\n'), text.size());
        std::string_view line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        constexpr const char* BLANKS = " \t\r\v\f";
        const size_t from = line.find_first_not_of(BLANKS);
        if (from == std::string_view::npos) continue;
        line = line.substr(from, line.find_last_not_of(BLANKS) + 1 - from);
        if (line.starts_with("file://")) {
            line.remove_prefix(7);
            if (line.starts_with("localhost/")) line.remove_prefix(9);
            // Files of other computers cannot be opened.
            if (line.starts_with('/')) out.push_back(decoded(line));
        } else if (line.starts_with('/')) out.emplace_back(line);
    }
    return out;
}

}  // namespace app
