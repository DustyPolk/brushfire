// Brushes of GIMP: .gbr has one picture, and .gih has some that take turns.
#include "files/brushes.hpp"

namespace files {

bool is_gimp(std::span<const uint8_t>) { return false; }
Box from_gimp(std::span<const uint8_t>, const std::string&) { throw BadFile("it cannot be read yet"); }

}  // namespace files
