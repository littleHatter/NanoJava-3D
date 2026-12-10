#include <assert.h>
#include "mixer.h"
static const SynthHw *hw;
void synth_init(const SynthHw *backend) { hw=backend; }
bool synth_channel_is_tone(unsigned channel) { return channel == 2; }

int main(void)
{
    static const int8_t wave[SYNTH_WAVE_LEN] = {16};
    static const int16_t effect[] = {4000};
    const unsigned gain[] = {0,100,200,300};
    for (unsigned i = 0; i < sizeof(gain)/sizeof(*gain); ++i) {
        int16_t mixed[2];
        mixer_init(32000);
        hw->wave(0,wave,SYNTH_WAVE_LEN,32000,127,0);
        hw->pcm16(1,effect,1,32000,127,127);
        hw->wave(2,wave,SYNTH_WAVE_LEN,32000,127,127);
        mixer_render_with_sfx_gain(mixed,1,gain[i]);
        assert(mixed[0] == 1024);
        assert(mixed[1] == 20 * (int)gain[i] + (24 * (int)gain[i]) / 100);
    }
}
