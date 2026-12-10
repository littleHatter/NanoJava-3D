#include <3ds/types.h>
#include <3ds/allocator/linear.h>
#include <3ds/ndsp/ndsp.h>
#include <3ds/ndsp/channel.h>
#include <3ds/services/dsp.h>
#include <3ds/result.h>
#include <3ds/thread.h>
#include <3ds/synchronization.h>
#include <3ds/svc.h>
#include <3ds/services/hid.h>
#include <stdio.h>
#include <stdatomic.h>

#include "probe.h"
#include "soundfont.h"
#include "../../src/audio/mixer.h"
#include "../../src/pal/pal.h"
void nj_log(const char *fmt, ...);

enum {
    CHANNEL = 0,
    SAMPLE_RATE = 32000,
    TICK_MS = 4,
    TICK_FRAMES = SAMPLE_RATE * TICK_MS / 1000,
    BUFFER_FRAMES = TICK_FRAMES * 4,
    BUFFER_COUNT = 3,
    BUFFER_BYTES = BUFFER_FRAMES * 2 * sizeof(int16_t),
};

static ndspWaveBuf buffers[BUFFER_COUNT];
static int16_t *samples;
static unsigned next_buffer;
static bool started, stop_worker;
static LightLock mixer_lock;
static Thread worker;
static unsigned underruns;

static atomic_uint output_gain = 100, effects_gain = 100;

void platform_set_gain(unsigned master, unsigned sfx)
{
    atomic_store_explicit(&output_gain, master, memory_order_relaxed);
    atomic_store_explicit(&effects_gain, sfx, memory_order_relaxed);
}

static void audio_worker(void *arg);

void platform_audio_init(bool bypass)
{
    started = stop_worker = false;
    next_buffer = underruns = 0;
    Result rc = ndspInit();
    if (R_FAILED(rc)) {
        nj_log("NDSP unavailable (0x%08lx); running silently", (unsigned long)(uint32_t)rc);
        return;
    }
    samples = linearAlloc(BUFFER_COUNT * BUFFER_BYTES);
    if (!samples) {
        nj_log("NDSP buffer allocation failed; running silently");
        ndspExit();
        return;
    }
    ndspChnReset(CHANNEL);
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnSetFormat(CHANNEL, NDSP_FORMAT_STEREO_PCM16);
    ndspChnSetRate(CHANNEL, SAMPLE_RATE);
    float mix[12] = {1.0f, 1.0f};
    ndspChnSetMix(CHANNEL, mix);
    for (unsigned i = 0; i < BUFFER_COUNT; ++i) {
        buffers[i] = (ndspWaveBuf){0};
        buffers[i].data_pcm16 = samples + i * BUFFER_FRAMES * 2;
        buffers[i].nsamples = BUFFER_FRAMES;
    }
    mixer_init(SAMPLE_RATE);
    const bool sampled = !bypass &&
        soundfont_open("sdmc:/3ds/NanoJavaM3G/soundfont.sf2", SAMPLE_RATE);
    nj_log("MIDI renderer: %s", sampled ? "external soundfont.sf2"
          : bypass ? "built-in (Y held)" : "built-in (no compatible soundfont.sf2)");
    LightLock_Init(&mixer_lock);
    s32 priority = 0x30;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    worker = threadCreate(audio_worker, NULL, 0x4000,
                          priority > 0x19 ? priority - 1 : priority, -1, false);
    if (!worker) {
        soundfont_close();
        nj_log("Could not start NDSP worker; running silently");
        ndspExit();
        linearFree(samples);
        samples = NULL;
        return;
    }
    nj_log("NDSP worker ready; MIDI and PCM, stereo at 32000 Hz");
}

static bool buffer_available(const ndspWaveBuf *buffer)
{
    return buffer->status == NDSP_WBUF_DONE || buffer->status == NDSP_WBUF_FREE;
}

static void refill_buffers(void)
{
    bool drained = true;
    for (unsigned i = 0; i < BUFFER_COUNT; ++i)
        drained &= buffers[i].status == NDSP_WBUF_DONE;
    if (drained)
        ++underruns;
    for (unsigned i = 0; i < BUFFER_COUNT; ++i) {
        ndspWaveBuf *buffer = &buffers[next_buffer];
        if (!buffer_available(buffer))
            break;
        int16_t *dst = samples + next_buffer * BUFFER_FRAMES * 2;
        const unsigned effects = atomic_load_explicit(&effects_gain, memory_order_relaxed);
        for (unsigned offset = 0; offset < BUFFER_FRAMES; offset += TICK_FRAMES) {
            synth_tick(TICK_MS);
            mixer_render_with_sfx_gain(dst + offset * 2, TICK_FRAMES, effects);
            if (soundfont_enabled())
                soundfont_mix(dst + offset * 2, TICK_FRAMES);
        }
        unsigned gain = atomic_load_explicit(&output_gain, memory_order_relaxed);
        if (gain != 100) {
            for (unsigned j = 0; j < BUFFER_FRAMES * 2; ++j) {
                int sample = (int)dst[j] * (int)gain / 100;
                dst[j] = (int16_t)(sample > 32767 ? 32767 : sample < -32768 ? -32768 : sample);
            }
        }
        DSP_FlushDataCache(dst, BUFFER_BYTES);
        ndspChnWaveBufAdd(CHANNEL, buffer);
        next_buffer = (next_buffer + 1) % BUFFER_COUNT;
    }
}

static void audio_worker(void *arg)
{
    for (;;) {
        LightLock_Lock(&mixer_lock);
        if (stop_worker) {
            LightLock_Unlock(&mixer_lock);
            return;
        }
        if (started)
            refill_buffers();
        LightLock_Unlock(&mixer_lock);
        svcSleepThread(4 * 1000 * 1000);
    }
}

void platform_audio_pause(bool paused)
{
    if (samples)
        ndspChnSetPaused(CHANNEL, paused);
}

void platform_audio_shutdown(void)
{
    if (!samples)
        return;
    LightLock_Lock(&mixer_lock);
    stop_worker = true;
    LightLock_Unlock(&mixer_lock);
    threadJoin(worker, UINT64_MAX);
    threadFree(worker);
    soundfont_close();
    ndspChnWaveBufClear(CHANNEL);
    ndspExit();
    linearFree(samples);
    samples = NULL;
    nj_log("NDSP shutdown complete; observed queue underruns: %u", underruns);
}

bool pal_audio_available(void)
{
    return samples != NULL;
}

void pal_audio_song(int slot, const NjaEvent *events, uint32_t count,
                    uint32_t start_ms, int volume)
{
    if (samples) {
        LightLock_Lock(&mixer_lock);
        synth_song(slot, events, count, start_ms, volume);
        started = true;
        LightLock_Unlock(&mixer_lock);
    }
}

void pal_audio_tone(int slot, const NjaEvent *events, uint32_t count,
                    uint32_t start_ms, int volume)
{
    if (samples) {
        LightLock_Lock(&mixer_lock);
        synth_tone(slot, events, count, start_ms, volume);
        started = true;
        LightLock_Unlock(&mixer_lock);
    }
}

void pal_audio_pcm(int slot, const int16_t *pcm, uint32_t count, uint32_t rate,
                   uint32_t start, int volume)
{
    if (samples) {
        LightLock_Lock(&mixer_lock);
        synth_pcm(slot, pcm, count, rate, start, volume);
        started = true;
        LightLock_Unlock(&mixer_lock);
    }
}

void pal_audio_stop(int slot)
{
    if (samples) {
        LightLock_Lock(&mixer_lock);
        synth_stop(slot);
        LightLock_Unlock(&mixer_lock);
    }
}

void pal_audio_volume(int slot, int volume)
{
    if (samples) {
        LightLock_Lock(&mixer_lock);
        synth_volume(slot, volume);
        LightLock_Unlock(&mixer_lock);
    }
}
