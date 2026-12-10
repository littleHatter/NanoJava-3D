#ifndef NJ_MIXER_H
#define NJ_MIXER_H

#include "synth.h"

void mixer_init(uint32_t sample_rate);
void mixer_render_with_sfx_gain(int16_t *stereo, uint32_t frames, unsigned sfx_gain);
void mixer_render(int16_t *stereo, uint32_t frames);

#endif
