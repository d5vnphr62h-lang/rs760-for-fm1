#include "../firmware/common/s760_pcm.h"

#include <stddef.h>
#include <stdint.h>

/* Freestanding replacement for the only C-library routine used by this
 * isolated PCM object. This is a target-link probe, not production libc. */
void *memset(void *dst, int value, size_t count)
{
    unsigned char *p = (unsigned char *)dst;
    size_t i;
    for (i = 0u; i < count; ++i) p[i] = (unsigned char)value;
    return dst;
}

int s760_target_probe(void)
{
    s760_pcm_engine_t engine;
    s760_pcm_init(&engine, 44100u, 120u);
    return (int)s760_pcm_active_voices(&engine);
}
