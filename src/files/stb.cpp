// The code of stb_image and QOI, with only what is needed.
#include <cstdlib>

namespace files {
// The most bytes that a picture may need at once. A small file can hold gigabytes behind its last row, and stb_image would unpack all of them.
thread_local size_t stb_most = 0;
}  // namespace files

// It does not clear what a damaged file leaves out, so all memory comes cleared.
#define STBI_MALLOC(n) std::calloc(1, n)
#define STBI_REALLOC(p, n) (size_t(n) > files::stb_most ? nullptr : std::realloc(p, n))
#define STBI_FREE(p) std::free(p)
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_GIF
#define STBI_ONLY_BMP
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define QOI_NO_STDIO
#define QOI_IMPLEMENTATION
#include "qoi.h"
