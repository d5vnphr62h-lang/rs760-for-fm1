#include "../firmware/common/s760_pcm.h"

#include <stdint.h>

int s760_target_probe(void)
{
    s760_pcm_engine_t engine;
    s760_pcm_init(&engine, 44100u, 120u);
    return (int)s760_pcm_active_voices(&engine);
}
