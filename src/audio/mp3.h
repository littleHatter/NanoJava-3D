#ifndef NJ_MP3_H
#define NJ_MP3_H

#include "media.h"

bool mp3_decode(const uint8_t *data, uint32_t len, NjaClip *clip);
void mp3_release(uint32_t capacity);

#endif
