#ifndef NJ_JPEG_H
#define NJ_JPEG_H

#include <stdint.h>

/* Returns a heap-owned, packed RGB888 image or NULL on failure. */
uint8_t *jpeg_decode_rgb(const uint8_t *data, int len, int *width, int *height);

#endif
