#include "jpeg.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_SIMD
#include "vendor/stb_image.h"

uint8_t *jpeg_decode_rgb(const uint8_t *data, int len, int *width, int *height)
{
    int components;
    if (!stbi_info_from_memory(data, len, width, height, &components))
        return NULL;
    /* Bound native decoder memory even on the Original 3DS. */
    if (*width <= 0 || *height <= 0 || *width > 2048 || *height > 2048 ||
        (int64_t)*width * *height > 1024 * 1024)
        return NULL;
    return stbi_load_from_memory(data, len, width, height, &components, 3);
}
