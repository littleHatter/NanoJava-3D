/* AMR-NB storage frames, decoded to 8 kHz mono PCM for MMAPI. */
#include <stdlib.h>
#include <string.h>

#include "../../src/audio/media.h"
#include "vendor/amr_interf_dec.h"

bool media_decode_amr(const uint8_t *data, uint32_t length, NjaClip *clip)
{
    static const uint8_t payload[] = {12, 13, 15, 17, 19, 20, 26, 31, 5};
    enum { SAMPLES_PER_FRAME = 160, MAX_FRAMES = 3000 };
    if (length < 7 || memcmp(data, "#!AMR\n", 6) != 0)
        return false;
    uint32_t frames = 0;
    for (uint32_t pos = 6; pos < length;) {
        unsigned type = (data[pos] >> 3) & 15;
        if ((data[pos] & 0x83) || (type > 8 && type != 15) || ++frames > MAX_FRAMES)
            return false;
        unsigned bytes = 1 + (type == 15 ? 0 : payload[type]);
        if (bytes > length - pos)
            return false;
        pos += bytes;
    }
    int16_t *pcm = malloc(frames * SAMPLES_PER_FRAME * sizeof(*pcm));
    if (!pcm)
        return false;
    void *decoder = Decoder_Interface_init();
    if (!decoder) {
        free(pcm);
        return false;
    }
    uint32_t pos = 6;
    for (uint32_t frame = 0; frame < frames; ++frame) {
        unsigned type = (data[pos] >> 3) & 15;
        Decoder_Interface_Decode(decoder, data + pos, pcm + frame * SAMPLES_PER_FRAME,
                                 !(data[pos] & 4));
        pos += 1 + (type == 15 ? 0 : payload[type]);
    }
    Decoder_Interface_exit(decoder);
    clip->kind = CLIP_PCM;
    clip->pcm = pcm;
    clip->samples = frames * SAMPLES_PER_FRAME;
    clip->rate = 8000;
    clip->length_ms = frames * 20;
    return true;
}
