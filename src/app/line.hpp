// A line of text that is being typed.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "app/keys.hpp"

namespace app {

struct Line {
    std::string text;
    size_t caret = 0;     // where the next letter goes, in bytes from the beginning
    bool marked = false;  // all of it is; then the next letter takes its place
    bool operator==(const Line&) const = default;

    static Line of(const std::string& text) { return {text, text.size(), true}; }
    void write(std::string_view more);
    // Does what a key does to a line. Letters do not come from here, but through `write`.
    void key(uint32_t key, Mods mods);

private:
    void cut(size_t from, size_t to);
    void go(size_t at);
};

// A name in a message. Nobody could read a message with one that goes on and on.
std::string quoted(const std::string& name);
std::string trimmed(const std::string& text);  // without blanks around it

// Where the letter before a place begins, and where the one after it ends.
size_t left_of(std::string_view text, size_t at);
size_t right_of(std::string_view text, size_t at);

}  // namespace app
