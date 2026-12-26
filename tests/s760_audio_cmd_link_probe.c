#include <stdint.h>
#include "s760_audio_cmd.h"

/* Retained only in the separate target link-probe ELF; never called by app. */
static s760_audio_cmd_queue_t probe_queue;

__attribute__((used, noinline))
int s760_audio_cmd_link_probe(void)
{
    s760_audio_cmd_t input = {
        S760_AUDIO_CMD_KEY_ON, 3u, 0u, 60u, 100u, 0, 0u
    };
    s760_audio_cmd_t output;

    s760_audio_cmd_queue_reset(&probe_queue);
    if (s760_audio_cmd_push(&probe_queue, &input) != 1)
        return -1;
    if (s760_audio_cmd_pop(&probe_queue, &output) != 1)
        return -2;
    if (output.type != S760_AUDIO_CMD_KEY_ON || output.note != 60u)
        return -3;
    return s760_audio_cmd_take_panic(&probe_queue);
}
