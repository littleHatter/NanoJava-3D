#ifndef NJ_SOUNDFONT_H
#define NJ_SOUNDFONT_H

#include "../../src/audio/synth.h"

bool soundfont_open(const char *path, int sample_rate);
bool soundfont_enabled(void);
void soundfont_close(void);
void soundfont_start(int slot, int volume);
void soundfont_stop(int slot, bool immediate);
void soundfont_volume(int slot, int volume);
void soundfont_dispatch(int slot, const NjaEvent *event);
void soundfont_mix(int16_t *pcm, unsigned frames);

#endif
