// The code of stb_image and QOI, with only what is needed.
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
