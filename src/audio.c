#include <pspaudiolib.h>
#include "audio.h"
#include "synth.h"

static void audio_callback(void *buf, unsigned int length, void *userdata)
{
    (void)userdata;
    synth_render((short *)buf, (int)length);
}

void audio_init(unsigned int seed)
{
    synth_init(seed);
    pspAudioInit();
    pspAudioSetChannelCallback(0, audio_callback, 0);
}

void audio_shutdown(void)
{
    pspAudioSetChannelCallback(0, 0, 0);
    pspAudioEnd();
}
