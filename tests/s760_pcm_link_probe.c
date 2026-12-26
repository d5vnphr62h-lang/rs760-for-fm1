#include <stdint.h>
#include "s760_pcm.h"

/*
 * Link-only target probe. The function is retained by the linker in a
 * dedicated audit ELF but is never called by the S-760 app. It verifies that
 * the complete PCM engine API links against the pinned Dinghy platform libc.
 */
static const int16_t probe_pcm[] = {
    0, 4096, 8192, 4096, 0, -4096, -8192, -4096
};

static const s760_pcm_sample_t probe_sample = {
    probe_pcm, 8u, 48000u, 0u, 0u, 60u, 0, 0u
};

__attribute__((used, noinline))
int s760_pcm_link_probe(void)
{
    s760_pcm_engine_t engine;
    s760_voice_handle_t handle;
    int32_t output[8];

    s760_pcm_init(&engine, 48000u, 120u);
    handle = s760_pcm_note_on_owned(&engine, &probe_sample, 0u, 60u, 100u, 0);
    if (handle == S760_VOICE_HANDLE_INVALID)
        return -1;
    if (s760_pcm_render(&engine, output, 4u) != 0)
        return -2;
    if (s760_pcm_note_off_handle(&engine, handle) != 0)
        return -3;
    return (int)s760_pcm_active_voices(&engine);
}
