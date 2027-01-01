// Text in UTF-8, as files bring it.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace files {

// How many bytes the letter at the front takes up, or 0 if it is none.
size_t letter(std::span<const uint8_t> text);
inline std::span<const uint8_t> bytes_of(std::string_view text) { return {reinterpret_cast<const uint8_t*>(text.data()), text.size()}; }
bool is_utf8(std::span<const uint8_t> text);
std::string as_utf8(std::span<const uint8_t> text);  // with U+FFFD for each byte that is wrong
void put_letter(std::string& to, uint32_t c);         // or U+FFFD for what is none

// What a file has as a name. It can be anything, and it comes to the screen and into our own files. So this gives one line, without spaces at
// its ends and without control characters, and cuts it after more letters than anybody reads.
std::string as_name(std::string_view text);
std::string as_note(std::string_view text);  // the same for a note, which may have several lines

}  // namespace files
