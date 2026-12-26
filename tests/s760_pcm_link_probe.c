#include <stdint.h>
#include "s760_sample_page.h"

/* Retained only in the separate target link-probe ELF; never called by app. */
uint8_t s760_sample_slot_payload_buffers[8u][S760_SAMPLE_PAGE_MAX_PAYLOAD_BYTES]
    __attribute__((section(".pool"), aligned(4), used));

static const uint8_t probe_page[52] __attribute__((aligned(4))) = {
    [0] = 'S', [1] = '7', [2] = 'P', [3] = 'G',
    [4] = 1u, [5] = 0u,
    [8] = 0x80u, [9] = 0xBBu,
    [12] = 4u,
    [16] = 60u,
    [18] = 3u,
    [40] = 8u,
    [45] = 0x10u,
    [47] = 0x20u,
    [49] = 0x10u
};

__attribute__((used, noinline))
int s760_pcm_link_probe(void)
{
    s760_pcm_engine_t engine;
    s760_pcm_sample_t sample;
    s760_sample_page_info_t info;
    s760_voice_handle_t handle;
    int32_t output[8];

    if (s760_sample_page_parse(probe_page, sizeof probe_page, 0u,
                               &sample, &info) != 0)
        return -1;
    s760_pcm_init(&engine, 48000u, 120u);
    handle = s760_pcm_note_on_owned(&engine, &sample, 0u, 60u, 100u, 0);
    if (handle == S760_VOICE_HANDLE_INVALID)
        return -2;
    if (s760_pcm_render(&engine, output, 4u) != 0)
        return -3;
    if (s760_pcm_note_off_handle(&engine, handle) != 0)
        return -4;
    return (int)s760_pcm_active_voices(&engine);
}
