// Brushes of Photoshop, in .abr files.
#include "files/brushes.hpp"

namespace files {

bool is_photoshop(std::span<const uint8_t>) { return false; }
Box from_photoshop(std::span<const uint8_t>, const std::string&) { throw BadFile("it cannot be read yet"); }

}  // namespace files
