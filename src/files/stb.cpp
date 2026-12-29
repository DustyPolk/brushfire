// The code of stb_image and QOI, with only what is needed.
#include <cstdlib>
// It does not clear what a damaged file leaves out, so all memory comes cleared.
#define STBI_MALLOC(n) std::calloc(1, n)
#define STBI_REALLOC(p, n) std::realloc(p, n)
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
