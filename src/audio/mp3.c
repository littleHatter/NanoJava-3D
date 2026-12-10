/* Decode short MMAPI MPEG Layer III clips into the existing mono PCM path. */
#include "mp3.h"

#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "vendor/minimp3.h"

#include <limits.h>
#include <stdlib.h>

enum {
    MAX_CLIP_SAMPLES = 2 * 1024 * 1024,
    MAX_TOTAL_SAMPLES = 6 * 1024 * 1024,
};

static uint32_t reserved_samples;

bool mp3_decode(const uint8_t *data, uint32_t len, NjaClip *clip)
{
    if (len > INT_MAX)
        return false;
    mp3dec_t decoder;
    mp3dec_init(&decoder);
    int16_t frame[MINIMP3_MAX_SAMPLES_PER_FRAME];
    uint32_t count = 0, capacity = 0, rate = 0;
    int16_t *pcm = NULL;
    while (len) {
        mp3dec_frame_info_t info = {0};
        int frames = mp3dec_decode_frame(&decoder, data, (int)len, frame, &info);
        if (info.frame_bytes <= 0 || (uint32_t)info.frame_bytes > len)
            break;
        data += info.frame_bytes;
        len -= (uint32_t)info.frame_bytes;
        if (frames <= 0)
            continue;
        if (info.layer != 3 || (info.channels != 1 && info.channels != 2) ||
            info.hz <= 0 || (rate && rate != (uint32_t)info.hz))
            goto failed;
        rate = (uint32_t)info.hz;
        uint32_t needed = count + (uint32_t)frames;
        uint32_t limit = MAX_TOTAL_SAMPLES - reserved_samples;
        if (limit > MAX_CLIP_SAMPLES)
            limit = MAX_CLIP_SAMPLES;
        if (needed > limit)
            goto failed;
        if (needed > capacity) {
            uint32_t next = capacity ? capacity * 2 : 4096;
            if (next > limit)
                next = limit;
            int16_t *grown = realloc(pcm, next * sizeof(*pcm));
            if (!grown)
                goto failed;
            pcm = grown;
            capacity = next;
        }
        for (int i = 0; i < frames; ++i) {
            int sample = frame[i * info.channels];
            if (info.channels == 2)
                sample = (sample + frame[i * 2 + 1]) / 2;
            pcm[count++] = (int16_t)sample;
        }
    }
    if (!count)
        goto failed;
    int16_t *trimmed = realloc(pcm, count * sizeof(*pcm));
    if (trimmed) {
        pcm = trimmed;
        capacity = count;
    }
    reserved_samples += capacity;
    clip->kind = CLIP_PCM;
    clip->pcm = pcm;
    clip->samples = count;
    clip->rate = rate;
    clip->length_ms = (uint32_t)((uint64_t)count * 1000 / rate);
    clip->mp3_capacity = capacity;
    return true;

failed:
    free(pcm);
    return false;
}

void mp3_release(uint32_t capacity)
{
    reserved_samples -= capacity;
}
