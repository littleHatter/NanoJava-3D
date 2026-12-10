/*
 * audio_host.c - audio for the host build: the synthesizer drives a
 * software model of the DS's 16 sound channels, mixed at 32768 Hz. With
 * --audio-out the mix is written to a WAV file (useful to check the
 * synthesizer without a DS).
 */
#include "host.h"
#include "../../src/audio/mixer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MIX_RATE 32768
#define TICK_MS  4

static bool ready;
static int64_t last_ms;
static FILE *out;
static uint32_t out_frames;

static void ensure_ready(void)
{
    if (!ready) {
        mixer_init(MIX_RATE);
        last_ms = pal_time_ms();
        ready = true;
    }
}

void host_audio_update(void)
{
    ensure_ready();
    int64_t now = pal_time_ms();
    while (now - last_ms >= TICK_MS) {
        synth_tick(TICK_MS);
        int16_t samples[2 * (MIX_RATE * TICK_MS / 1000)];
        const uint32_t frames = MIX_RATE * TICK_MS / 1000;
        mixer_render(samples, frames);
        if (out)
            out_frames += (uint32_t)fwrite(samples, sizeof(int16_t) * 2, frames, out);
        last_ms += TICK_MS;
    }
}

static void write_header(void)
{
    uint32_t data = out_frames * 4;
    uint8_t  h[44];
    memcpy(h, "RIFF", 4);
    uint32_t v = 36 + data;
    memcpy(h + 4, &v, 4);
    memcpy(h + 8, "WAVEfmt ", 8);
    v = 16;
    memcpy(h + 16, &v, 4);
    uint16_t fmt[2] = {1, 2};
    memcpy(h + 20, fmt, 4);
    v = MIX_RATE;
    memcpy(h + 24, &v, 4);
    v = MIX_RATE * 4;
    memcpy(h + 28, &v, 4);
    uint16_t align[2] = {4, 16};
    memcpy(h + 32, align, 4);
    memcpy(h + 36, "data", 4);
    memcpy(h + 40, &data, 4);
    fseek(out, 0, SEEK_SET);
    fwrite(h, 1, sizeof h, out);
}

bool host_audio_open(const char *path)
{
    out = fopen(path, "wb");
    if (!out)
        return false;
    write_header();
    return true;
}

void host_audio_close(void)
{
    if (out) {
        write_header();
        fclose(out);
        out = NULL;
    }
}

/* ------------------------------------------------------------------------ */
/* pal.h                                                                    */

bool pal_audio_available(void)
{
    return true;
}

void pal_audio_song(int slot, const NjaEvent *ev, uint32_t n, uint32_t start_ms, int volume)
{
    ensure_ready();
    synth_song(slot, ev, n, start_ms, volume);
}

void pal_audio_pcm(int slot, const int16_t *pcm, uint32_t samples, uint32_t rate,
                   uint32_t start, int volume)
{
    ensure_ready();
    synth_pcm(slot, pcm, samples, rate, start, volume);
}

void pal_audio_stop(int slot)
{
    ensure_ready();
    synth_stop(slot);
}

void pal_audio_volume(int slot, int volume)
{
    ensure_ready();
    synth_volume(slot, volume);
}
