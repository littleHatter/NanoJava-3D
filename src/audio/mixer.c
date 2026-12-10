/* Software model of the DS sound channels, shared by host and 3DS. */
#include "mixer.h"
#include <string.h>

enum { CH_OFF, CH_WAVE, CH_NOISE, CH_PCM };

typedef struct {
    int            kind;
    const int8_t  *wave;
    const int16_t *pcm;
    uint32_t       len;       /* samples */
    uint64_t       pos;       /* 32.32 fixed point sample position */
    uint64_t       step;
    int            vol, pan;
    uint16_t       lfsr;
    int            noise_out;
} Channel;

static Channel  channels[SYNTH_CHANNELS];
static uint32_t mix_rate;

static uint64_t step_for(uint32_t rate)
{
    return ((uint64_t)rate << 32) / mix_rate;
}

static void hw_wave(int ch, const int8_t *data, int len, uint32_t rate, int vol, int pan)
{
    Channel *c = &channels[ch];
    c->kind = CH_WAVE;
    c->wave = data;
    c->len = (uint32_t)len;
    c->pos = 0;
    c->step = step_for(rate);
    c->vol = vol;
    c->pan = pan;
}

static void hw_noise(int ch, uint32_t rate, int vol, int pan)
{
    Channel *c = &channels[ch];
    c->kind = CH_NOISE;
    c->pos = 0;
    c->step = step_for(rate);
    c->vol = vol;
    c->pan = pan;
    c->lfsr = 0x7FFF;
}

static void hw_pcm16(int ch, const int16_t *data, uint32_t samples, uint32_t rate, int vol, int pan)
{
    Channel *c = &channels[ch];
    c->kind = CH_PCM;
    c->pcm = data;
    c->len = samples;
    c->pos = 0;
    c->step = step_for(rate);
    c->vol = vol;
    c->pan = pan;
}

static void hw_volume(int ch, int vol, int pan)
{
    channels[ch].vol = vol;
    channels[ch].pan = pan;
}

static void hw_rate(int ch, uint32_t rate)
{
    channels[ch].step = step_for(rate);
}

static void hw_stop(int ch)
{
    channels[ch].kind = CH_OFF;
}

static bool hw_active(int ch)
{
    return channels[ch].kind != CH_OFF;
}

static const SynthHw mixer_hw = {
    hw_wave, hw_noise, hw_pcm16, hw_volume, hw_rate, hw_stop, hw_active
};

static int next_sample(Channel *c)
{
    int s = 0;
    switch (c->kind) {
    case CH_WAVE: {
        uint32_t index = (uint32_t)(c->pos >> 32);
        /* Built-in waveforms have 32 samples. Avoid per-sample division. */
        index = c->len == SYNTH_WAVE_LEN ? index & (SYNTH_WAVE_LEN - 1)
                                        : index % c->len;
        s = c->wave[index] * 256;
        break;
    }
    case CH_PCM:
        if ((c->pos >> 32) >= c->len) {
            c->kind = CH_OFF;
            return 0;
        }
        s = c->pcm[c->pos >> 32];
        break;
    case CH_NOISE: {
        /* The DS's 15-bit LFSR noise, clocked at the channel rate. */
        uint64_t before = c->pos >> 32;
        uint64_t after = (c->pos + c->step) >> 32;
        for (uint64_t i = before; i < after; i++) {
            int bit = c->lfsr & 1;
            c->lfsr >>= 1;
            if (bit)
                c->lfsr ^= 0x6000;
            c->noise_out = bit ? -0x7FFF : 0x7FFF;
        }
        s = c->noise_out;
        break;
    }
    default:
        return 0;
    }
    c->pos += c->step;
    return s;
}

void mixer_render_with_sfx_gain(int16_t *dst, uint32_t frames, unsigned sfx_gain)
{
    bool effects[SYNTH_CHANNELS] = {false};
    if (sfx_gain != 100) {
        for (unsigned i = 0; i < SYNTH_CHANNELS; ++i)
            effects[i] = channels[i].kind == CH_PCM || synth_channel_is_tone(i);
    }
    for (uint32_t f = 0; f < frames; f++) {
        int32_t l = 0, r = 0;
        for (int i = 0; i < SYNTH_CHANNELS; i++) {
            Channel *c = &channels[i];
            if (c->kind == CH_OFF)
                continue;
            int32_t s = next_sample(c) * c->vol / 127;
            if (effects[i])
                s = s * (int)sfx_gain / 100;
            l += s * (127 - c->pan) / 127;
            r += s * c->pan / 127;
        }
        /* Same headroom as the DS mixer: 16 full channels would clip. */
        l /= 4;
        r /= 4;
        *dst++ = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
        *dst++ = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    }
}

void mixer_render(int16_t *dst, uint32_t frames)
{
    mixer_render_with_sfx_gain(dst, frames, 100);
}

void mixer_init(uint32_t sample_rate)
{
    mix_rate = sample_rate;
    memset(channels, 0, sizeof channels);
    synth_init(&mixer_hw);
}
