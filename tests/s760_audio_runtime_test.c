#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../firmware/common/s760_audio_runtime.h"

static uint32_t enter_irq(void *ctx)
{
    uint32_t *depth = (uint32_t *)ctx;
    ++*depth;
    return *depth;
}

static void leave_irq(void *ctx, uint32_t state)
{
    uint32_t *depth = (uint32_t *)ctx;
    assert(*depth == state);
    --*depth;
}

static const int16_t pcm[64] = {
  0, 1000, 2000, 3000, 4000, 5000, 6000, 7000,
  8000, 9000, 10000, 11000, 12000, 13000, 14000, 15000,
  16000, 15000, 14000, 13000, 12000, 11000, 10000, 9000,
  8000, 7000, 6000, 5000, 4000, 3000, 2000, 1000,
  0, -1000, -2000, -3000, -4000, -5000, -6000, -7000,
  -8000, -9000, -10000, -11000, -12000, -13000, -14000, -15000,
  -16000, -15000, -14000, -13000, -12000, -11000, -10000, -9000,
  -8000, -7000, -6000, -5000, -4000, -3000, -2000, -1000
};

int main(void)
{
    s760_pcm_sample_t sample = { pcm, 64u, 48000u, 0u, 0u, 60u, 0, 0u };
    const s760_pcm_sample_t *slots[S760_AUDIO_RUNTIME_SLOTS] = { &sample, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
    s760_audio_runtime_t runtime;
    int32_t out[512];
    assert(s760_audio_runtime_init(&runtime, 48000u, 20u, slots) == 0);
    assert(s760_audio_runtime_key_on(&runtime, 2u, 0u, 60u, 100u, 0, 0u) == 1);
    assert(runtime.queue.slots[0].step_q32 ==
           s760_pcm_pitch_step(48000u, 48000u, 60u, 60u, 0));
    assert(s760_audio_runtime_render(&runtime, out, 32u) == 0);
    assert(s760_audio_runtime_active_voices(&runtime) == 1u);
    assert(s760_audio_runtime_active_sample_mask(&runtime) == 1u);
    assert(s760_audio_runtime_queue_empty(&runtime));
    assert(s760_audio_runtime_key_off(&runtime, 2u) == 1);
    assert(s760_audio_runtime_render(&runtime, out, 32u) == 0);
    assert(s760_audio_runtime_active_voices(&runtime) == 1u); /* release tail */
    assert(s760_audio_runtime_all_off(&runtime) == 1);
    assert(s760_audio_runtime_render(&runtime, out, 256u) == 0);
    assert(s760_audio_runtime_active_voices(&runtime) == 0u);
    assert(s760_audio_runtime_active_sample_mask(&runtime) == 0u);
    assert(s760_audio_runtime_init(&runtime, 48000u, 20u, slots) == 0);
    assert(s760_audio_runtime_key_on(&runtime, 2u, 0u, 60u, 100u, 0, 0u) == 1);
    assert(s760_audio_runtime_key_on(&runtime, 3u, 1u, 61u, 100u, 0, 0u) == 1);
    assert(s760_audio_runtime_render(&runtime, out, 32u) == 0);
    assert(runtime.key_handles[2] != S760_VOICE_HANDLE_INVALID);
    assert(runtime.key_handles[3] != S760_VOICE_HANDLE_INVALID);
    assert(s760_audio_runtime_all_off_channel(&runtime, 1u) == 1);
    assert(s760_audio_runtime_render(&runtime, out, 32u) == 0);
    assert(runtime.key_handles[2] != S760_VOICE_HANDLE_INVALID);
    assert(runtime.key_handles[3] == S760_VOICE_HANDLE_INVALID);
    assert(s760_audio_runtime_all_off(&runtime) == 1);
    assert(s760_audio_runtime_render(&runtime, out, 256u) == 0);
    assert(runtime.key_handles[2] == S760_VOICE_HANDLE_INVALID);
    assert(runtime.key_handles[3] == S760_VOICE_HANDLE_INVALID);
    assert(s760_audio_runtime_key_on(&runtime, 27u, 0u, 60u, 100u, 0, 0u) == -1);
    assert(s760_audio_runtime_midi_on(&runtime, 0u, 60u, 100u, 0, 1u) == -1);

    /* Command dispatch is bounded per 256-frame audio block. A backlog
     * remains queued for the next block rather than extending one ISR without
     * a limit. */
    {
        uint32_t i;
        assert(s760_audio_runtime_init(&runtime, 48000u, 20u, slots) == 0);
        for (i = 0u; i < S760_AUDIO_RUNTIME_MAX_COMMANDS_PER_BLOCK + 4u; ++i)
            assert(s760_audio_runtime_midi_off(&runtime, 0u, (uint8_t)(60u + i)) == 1);
        assert(runtime.queue.write_index - runtime.queue.read_index ==
               S760_AUDIO_RUNTIME_MAX_COMMANDS_PER_BLOCK + 4u);
        assert(s760_audio_runtime_render(&runtime, out, 1u) == 0);
        assert(runtime.queue.write_index - runtime.queue.read_index == 4u);
        assert(!s760_audio_runtime_queue_empty(&runtime));
        assert(s760_audio_runtime_render(&runtime, out, 1u) == 0);
        assert(s760_audio_runtime_queue_empty(&runtime));
    }

    /* Slot replacement is rejected while a voice or queued note references it,
     * and published only inside the supplied ISR-exclusion window. */
    {
        s760_pcm_sample_t replacement = { pcm, 64u, 48000u, 0u, 0u, 62u, 0, 0u };
        const s760_pcm_sample_t *slots2[S760_AUDIO_RUNTIME_SLOTS] =
            { &sample, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
        uint32_t irq_depth = 0u;
        assert(s760_audio_runtime_init(&runtime, 48000u, 20u, slots2) == 0);
        assert(s760_audio_runtime_key_on(&runtime, 1u, 0u, 60u, 100u, 0, 0u) == 1);
        assert(s760_audio_runtime_render(&runtime, out, 32u) == 0);
        assert(s760_audio_runtime_replace_slot_quiescent(&runtime, 0u, &replacement,
               enter_irq, leave_irq, &irq_depth) == 0);
        assert(irq_depth == 0u);
        assert(s760_audio_runtime_all_off(&runtime) == 1);
        assert(s760_audio_runtime_render(&runtime, out, 256u) == 0);
        assert(s760_audio_runtime_active_sample_mask(&runtime) == 0u);
        assert(s760_audio_runtime_key_on(&runtime, 1u, 0u, 60u, 100u, 0, 0u) == 1);
        assert(s760_audio_runtime_replace_slot_quiescent(&runtime, 0u, &sample,
               enter_irq, leave_irq, &irq_depth) == 0); /* queued command */
        assert(s760_audio_runtime_render(&runtime, out, 32u) == 0);
        assert(s760_audio_runtime_all_off(&runtime) == 1);
        assert(s760_audio_runtime_render(&runtime, out, 256u) == 0);
        assert(s760_audio_runtime_replace_slot_quiescent(&runtime, 0u, &replacement,
               enter_irq, leave_irq, &irq_depth) == 1);
        assert(runtime.slots[0] == &replacement);
        assert(irq_depth == 0u);
    }
    puts("S-760 audio runtime dispatcher tests passed");
    return 0;
}
