#include "soundfont.h"

#define TSF_IMPLEMENTATION
#include "vendor/tsf.h"

enum { MIDI_CHANNELS = 16, DRUMS = 9, VOICES_PER_PLAYER = 24,
       MIX_CHUNK = 128, MAX_BANK_BYTES = 8 * 1024 * 1024 };

static tsf *players[SYNTH_SLOTS];
static float gains[SYNTH_SLOTS];

static int read_bank(void *file, void *buffer, unsigned bytes)
{
    return (int)fread(buffer, 1, bytes, file);
}

static int skip_bank(void *file, unsigned bytes)
{
    return fseek(file, (long)bytes, SEEK_CUR) == 0;
}

bool soundfont_open(const char *path, int sample_rate)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return false;
    bool size_ok = fseek(file, 0, SEEK_END) == 0;
    long size = size_ok ? ftell(file) : -1;
    if (size <= 0 || size > MAX_BANK_BYTES || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return false;
    }
    struct tsf_stream stream = {file, read_bank, skip_bank};
    players[0] = tsf_load(&stream);
    fclose(file);
    if (!players[0] || tsf_get_presetcount(players[0]) <= 0) {
        soundfont_close();
        return false;
    }
    for (int slot = 0; slot < SYNTH_SLOTS; ++slot) {
        if (slot)
            players[slot] = tsf_copy(players[0]);
        if (!players[slot] || !tsf_set_max_voices(players[slot], VOICES_PER_PLAYER)) {
            soundfont_close();
            return false;
        }
        tsf_set_output(players[slot], TSF_STEREO_INTERLEAVED, sample_rate, -6.0f);
        if (!tsf_channel_set_presetindex(players[slot], MIDI_CHANNELS - 1, 0)) {
            soundfont_close();
            return false;
        }
    }
    return true;
}

bool soundfont_enabled(void)
{
    return players[0] != NULL;
}

void soundfont_close(void)
{
    for (int slot = 0; slot < SYNTH_SLOTS; ++slot) {
        tsf_close(players[slot]);
        players[slot] = NULL;
    }
}

void soundfont_volume(int slot, int volume)
{
    gains[slot] = volume / 100.0f;
}

void soundfont_start(int slot, int volume)
{
    tsf *player = players[slot];
    soundfont_volume(slot, volume);
    for (int channel = 0; channel < MIDI_CHANNELS; ++channel) {
        tsf_channel_midi_control(player, channel, 121, 0);
        tsf_channel_set_sustain(player, channel, 0);
        tsf_channel_set_pitchwheel(player, channel, 8192);
        tsf_channel_set_presetindex(player, channel, 0);
        tsf_channel_set_presetnumber(player, channel, 0, channel == DRUMS);
    }
}

void soundfont_stop(int slot, bool immediate)
{
    tsf *player = players[slot];
    for (int channel = 0; channel < MIDI_CHANNELS; ++channel) {
        if (immediate)
            tsf_channel_sounds_off_all(player, channel);
        else
            tsf_channel_note_off_all(player, channel);
    }
}

void soundfont_dispatch(int slot, const NjaEvent *event)
{
    tsf *player = players[slot];
    int channel = event->status & 15;
    int kind = event->status & 0xf0;
    switch (kind) {
    case 0x80:
        tsf_channel_note_off(player, channel, event->d1);
        break;
    case 0x90:
        if (event->d2)
            tsf_channel_note_on(player, channel, event->d1, event->d2 / 127.0f);
        else
            tsf_channel_note_off(player, channel, event->d1);
        break;
    case 0xb0:
        tsf_channel_midi_control(player, channel, event->d1, event->d2);
        break;
    case 0xc0:
        tsf_channel_set_presetnumber(player, channel, event->d1, channel == DRUMS);
        break;
    case 0xe0:
        tsf_channel_set_pitchwheel(player, channel, (event->d2 << 7) | event->d1);
        break;
    }
}

void soundfont_mix(int16_t *pcm, unsigned frames)
{
    while (frames) {
        unsigned chunk = frames > MIX_CHUNK ? MIX_CHUNK : frames;
        float sum[MIX_CHUNK * 2] = {0};
        float rendered[MIX_CHUNK * 2];
        for (int slot = 0; slot < SYNTH_SLOTS; ++slot) {
            if (!tsf_active_voice_count(players[slot]))
                continue;
            tsf_render_float(players[slot], rendered, (int)chunk, 0);
            for (unsigned i = 0; i < chunk * 2; ++i)
                sum[i] += rendered[i] * gains[slot];
        }
        for (unsigned i = 0; i < chunk * 2; ++i) {
            float sample = pcm[i] + sum[i] * 32768.0f;
            pcm[i] = (int16_t)(sample > 32767 ? 32767 : sample < -32768 ? -32768 : sample);
        }
        pcm += chunk * 2;
        frames -= chunk;
    }
}
