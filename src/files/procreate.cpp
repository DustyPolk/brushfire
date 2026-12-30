// Brushes of Procreate: a ZIP file with a keyed archive for each brush.
#include "files/brushes.hpp"

namespace files {

bool is_procreate(std::span<const uint8_t>) { return false; }
Box from_procreate(std::span<const uint8_t>) { throw BadFile("it cannot be read yet"); }

}  // namespace files
