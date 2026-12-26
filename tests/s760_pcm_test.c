#include "../firmware/common/s760_pcm.h"

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>

static const int16_t ramp[] = {0, 1000, 2000, 3000, 4000, 5000, 6000, 7000};
static const s760_pcm_sample_t sample = {
    ramp, 8u, 48000u, 2u, 6u, 60u, 0, 1u
};

static void test_validation(void)
{
    s760_pcm_sample_t bad = sample;
    assert(s760_pcm_sample_valid(&sample));
    bad.pcm = NULL;
    assert(!s760_pcm_sample_valid(&bad));
    bad = sample; bad.frames = 0u;
    assert(!s760_pcm_sample_valid(&bad));
    bad = sample; bad.loop_end = 9u;
    assert(!s760_pcm_sample_valid(&bad));
    bad = sample; bad.loop_start = 6u; bad.loop_end = 6u;
    assert(!s760_pcm_sample_valid(&bad));
}

static void test_pitch(void)
{
    uint64_t root = s760_pcm_pitch_step(48000u, 48000u, 60u, 60u, 0);
    uint64_t up = s760_pcm_pitch_step(48000u, 48000u, 72u, 60u, 0);
    uint64_t down = s760_pcm_pitch_step(48000u, 48000u, 48u, 60u, 0);
    uint64_t semitone_up = s760_pcm_pitch_step(48000u, 48000u, 61u, 60u, 0);
    uint64_t semitone_down = s760_pcm_pitch_step(48000u, 48000u, 59u, 60u, 0);
    assert(root == S760_PCM_Q32_ONE);
    assert(up == root * 2u);
    assert(down * 2u == root);
    assert(semitone_up > root && semitone_up < root + root / 16u);
    assert(semitone_down < root && semitone_down > root - root / 16u);
    assert(s760_pcm_pitch_step(0u, 48000u, 60u, 60u, 0) == 0u);
    assert(s760_pcm_pitch_step(48000u, 48000u, 60u, 60u, 101) == 0u);
    /* The documented +/-60-semitone endpoints are inclusive. */
    assert(s760_pcm_pitch_step(48000u, 48000u, 120u, 60u, 0) == root * 32u);
    assert(s760_pcm_pitch_step(48000u, 48000u, 0u, 60u, 0) == root / 32u);
    assert(s760_pcm_pitch_step(48000u, 48000u, 121u, 60u, 0) == 0u);
    assert(s760_pcm_pitch_step(48000u, 48000u, 127u, 60u, 0) == 0u);

    /* Large intermediate product, but a representable final quotient. */
    assert(s760_pcm_pitch_step(UINT32_MAX, UINT32_MAX, 120u, 60u, 0) ==
           S760_PCM_Q32_ONE * 32u);
    assert(s760_pcm_pitch_step(UINT32_MAX, UINT32_MAX, 0u, 60u, 0) ==
           S760_PCM_Q32_ONE / 32u);
    /* A genuinely unrepresentable result must still reject safely. */
    assert(s760_pcm_pitch_step(UINT32_MAX, 1u, 120u, 60u, 0) == 0u);
}

static void test_fine_tune_accuracy(void)
{
    int cents;
    double worst_error = 0.0;
    int worst_cents = 0;
    for (cents = -100; cents <= 100; ++cents) {
        uint64_t step = s760_pcm_pitch_step(48000u, 48000u, 60u, 60u, (int8_t)cents);
        double actual = (double)step / 4294967296.0;
        double expected = pow(2.0, (double)cents / 1200.0);
        double error = fabs(1200.0 * log(actual / expected) / log(2.0));
        assert(step != 0u);
        if (error > worst_error) {
            worst_error = error;
            worst_cents = cents;
        }
    }
    printf("fine_tune worst error: %.6f cents at %+d cents\n", worst_error, worst_cents);
    assert(worst_error <= 0.5);
}

static void test_render_loop_and_pan(void)
{
    s760_pcm_engine_t e;
    int32_t out[20];
    s760_pcm_init(&e, 48000u, 10u);
    assert(s760_pcm_note_on(&e, &sample, 60u, 127u, -64) == 0);
    assert(s760_pcm_render(&e, out, 10u) == 0);
    assert(out[0] == 0 && out[1] == 0);
    assert(out[2] == 1000 && out[3] == 0);
    assert(out[4] == 2000 && out[5] == 0);
    assert(out[6] == 3000 && out[7] == 0);
    assert(out[8] == 4000 && out[9] == 0);
    assert(out[10] == 5000 && out[11] == 0);
    assert(out[12] == 2000 && out[13] == 0);
    assert(out[14] == 3000 && out[15] == 0);
    assert(s760_pcm_active_voices(&e) == 1u);
}

static void test_release_and_all_notes_off(void)
{
    s760_pcm_engine_t e;
    int32_t out[2];
    uint32_t i;
    s760_pcm_init(&e, 1000u, 4u);
    assert(s760_pcm_note_on(&e, &sample, 60u, 127u, 0) == 0);
    s760_pcm_note_off(&e, 60u);
    for (i = 0u; i < 8u; ++i) assert(s760_pcm_render(&e, out, 1u) == 0);
    assert(s760_pcm_active_voices(&e) == 0u);
    assert(out[0] == 0 && out[1] == 0);
    assert(s760_pcm_note_on(&e, &sample, 61u, 100u, 0) == 0);
    s760_pcm_all_notes_off(&e);
    for (i = 0u; i < 8u; ++i) s760_pcm_render(&e, out, 1u);
    assert(s760_pcm_active_voices(&e) == 0u);
}

static void test_voice_steal_and_invalid_start(void)
{
    s760_pcm_engine_t e;
    unsigned i;
    s760_pcm_init(&e, 48000u, 20u);
    assert(s760_pcm_note_on(&e, &sample, 60u, 100u, 0) >= 0);
    for (i = 1u; i < S760_PCM_MAX_VOICES; ++i)
        assert(s760_pcm_note_on(&e, &sample, (uint8_t)(60u + i), 100u, 0) >= 0);
    assert(s760_pcm_active_voices(&e) == S760_PCM_MAX_VOICES);
    assert(e.voice_steals == 0u);
    s760_pcm_note_off(&e, 60u);
    assert(s760_pcm_note_on(&e, &sample, 80u, 100u, 0) >= 0);
    assert(s760_pcm_active_voices(&e) == S760_PCM_MAX_VOICES);
    assert(e.voice_steals == 1u);
    assert(s760_pcm_note_on(&e, NULL, 60u, 100u, 0) == -1);
    assert(s760_pcm_note_on(&e, &sample, 60u, 0u, 0) == -1);
}

static void test_voice_age_counter_wrap(void)
{
    s760_pcm_engine_t e;
    int oldest_slot;
    s760_pcm_init(&e, 48000u, 20u);
    e.age_counter = UINT32_MAX - 1u;
    assert(s760_pcm_note_on(&e, &sample, 60u, 100u, 0) == 0); /* age UINT32_MAX */
    assert(s760_pcm_note_on(&e, &sample, 61u, 100u, 0) == 1); /* age 0 after wrap */
    assert(s760_pcm_note_on(&e, &sample, 62u, 100u, 0) == 2); /* age 1 */
    assert(s760_pcm_note_on(&e, &sample, 63u, 100u, 0) == 3); /* fill pool */
    s760_pcm_note_off(&e, 60u);
    s760_pcm_note_off(&e, 61u);
    oldest_slot = s760_pcm_note_on(&e, &sample, 80u, 100u, 0);
    assert(oldest_slot == 0);
    assert(e.voices[0].note == 80u);
    assert(e.voices[1].note == 61u);
}


static void test_channel_fifo_and_handles(void)
{
    s760_pcm_engine_t e;
    s760_voice_handle_t h1, h2, h_other, stale;
    int slot;
    s760_pcm_init(&e, 48000u, 100u);

    h1 = s760_pcm_note_on_owned(&e, &sample, 0u, 60u, 100u, 0);
    h2 = s760_pcm_note_on_owned(&e, &sample, 0u, 60u, 100u, 0);
    h_other = s760_pcm_note_on_owned(&e, &sample, 1u, 60u, 100u, 0);
    assert(h1 != S760_VOICE_HANDLE_INVALID);
    assert(h2 != S760_VOICE_HANDLE_INVALID && h2 != h1);
    assert(h_other != S760_VOICE_HANDLE_INVALID);
    assert(s760_pcm_note_off_channel(&e, 0u, 60u) == 0);
    assert(e.voices[h1 & 3u].releasing == 1u);
    assert(e.voices[h2 & 3u].releasing == 0u);
    assert(e.voices[h_other & 3u].releasing == 0u);
    assert(s760_pcm_note_off_channel(&e, 0u, 60u) == 0);
    assert(e.voices[h2 & 3u].releasing == 1u);
    assert(s760_pcm_note_off_channel(&e, 0u, 60u) == -1);
    assert(s760_pcm_note_off_handle(&e, h_other) == 0);
    assert(e.voices[h_other & 3u].releasing == 1u);
    assert(s760_pcm_note_off_handle(&e, h_other) == -1);

    /* A handle must not target a later activation that reuses its slot. */
    s760_pcm_init(&e, 48000u, 100u);
    stale = s760_pcm_note_on_owned(&e, &sample, 2u, 64u, 100u, 0);
    assert(stale != S760_VOICE_HANDLE_INVALID);
    assert(s760_pcm_note_off_handle(&e, stale) == 0);
    slot = (int)(stale & 3u);
    e.voices[slot].active = 0u; /* deterministic slot-reuse fixture */
    {
        s760_voice_handle_t fresh = s760_pcm_note_on_owned(&e, &sample, 2u, 65u, 100u, 0);
        assert(fresh != S760_VOICE_HANDLE_INVALID && fresh != stale);
        assert(s760_pcm_note_off_handle(&e, stale) == -1);
        assert(e.voices[fresh & 3u].releasing == 0u);
        assert(s760_pcm_note_off_handle(&e, fresh) == 0);
    }
    assert(s760_pcm_all_notes_off_channel(&e, 2u) == 0);
    assert(s760_pcm_note_on_owned(&e, &sample, 16u, 60u, 100u, 0) ==
           S760_VOICE_HANDLE_INVALID);

    /* A real allocator steal invalidates the handle of the displaced voice. */
    s760_pcm_init(&e, 48000u, 100u);
    {
        s760_voice_handle_t old_handles[S760_PCM_MAX_VOICES];
        s760_voice_handle_t replacement;
        unsigned i;
        for (i = 0u; i < S760_PCM_MAX_VOICES; ++i) {
            old_handles[i] = s760_pcm_note_on_owned(&e, &sample, 3u,
                                  (uint8_t)(70u + i), 100u, 0);
            assert(old_handles[i] != S760_VOICE_HANDLE_INVALID);
        }
        replacement = s760_pcm_note_on_owned(&e, &sample, 3u, 90u, 100u, 0);
        assert(replacement != S760_VOICE_HANDLE_INVALID);
        assert(e.voice_steals == 1u);
        assert(s760_pcm_note_off_handle(&e, old_handles[0]) == -1);
        assert(s760_pcm_note_off_handle(&e, replacement) == 0);
    }
}


static void test_channel_all_notes_off_and_release_idempotence(void)
{
    s760_pcm_engine_t e;
    s760_voice_handle_t ch0a, ch0b, ch1;
    int32_t out[2];
    uint32_t first_step;

    s760_pcm_init(&e, 1000u, 4u);
    ch0a = s760_pcm_note_on_owned(&e, &sample, 0u, 60u, 127u, 0);
    ch0b = s760_pcm_note_on_owned(&e, &sample, 0u, 62u, 127u, 0);
    ch1 = s760_pcm_note_on_owned(&e, &sample, 1u, 64u, 127u, 0);
    assert(ch0a != S760_VOICE_HANDLE_INVALID);
    assert(ch0b != S760_VOICE_HANDLE_INVALID);
    assert(ch1 != S760_VOICE_HANDLE_INVALID);

    assert(s760_pcm_all_notes_off_channel(&e, 0u) == 2);
    assert(e.voices[ch0a & 3u].releasing == 1u);
    assert(e.voices[ch0b & 3u].releasing == 1u);
    assert(e.voices[ch1 & 3u].releasing == 0u);
    assert(s760_pcm_active_voices(&e) == 3u);

    assert(s760_pcm_note_off_handle(&e, ch1) == 0);
    first_step = e.voices[ch1 & 3u].envelope_step_q16;
    assert(s760_pcm_note_off_handle(&e, ch1) == -1);
    assert(e.voices[ch1 & 3u].envelope_step_q16 == first_step);

    /* Rendering must complete the release and retire all three voices. */
    while (s760_pcm_active_voices(&e) != 0u)
        assert(s760_pcm_render(&e, out, 1u) == 0);
    assert(s760_pcm_active_voices(&e) == 0u);
}


static void test_release_timing_and_invalid_boundaries(void)
{
    static const int16_t pcm[16] = {
        1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000,
        9000, 10000, 11000, 12000, 13000, 14000, 15000, 16000
    };
    static const int16_t short_pcm[3] = {1000, 2000, 3000};
    const s760_pcm_sample_t timed = {
        pcm, 16u, 1000u, 0u, 0u, 60u, 0, 0u
    };
    const s760_pcm_sample_t short_sample = {
        short_pcm, 3u, 1000u, 0u, 0u, 60u, 0, 0u
    };
    s760_pcm_engine_t e;
    s760_voice_handle_t handle;
    int32_t out[8];
    uint32_t initial_step;

    /* Four milliseconds at 1 kHz must retire the voice after four
     * release samples, not restart or extend when Note Off is repeated. */
    s760_pcm_init(&e, 1000u, 4u);
    handle = s760_pcm_note_on_owned(&e, &timed, 0u, 60u, 127u, 0);
    assert(handle != S760_VOICE_HANDLE_INVALID);
    assert(s760_pcm_render(&e, out, 2u) == 0);
    assert(s760_pcm_note_off_handle(&e, handle) == 0);
    initial_step = e.voices[handle & 3u].envelope_step_q16;
    assert(initial_step == 16384u);
    assert(s760_pcm_render(&e, out, 3u) == 0);
    assert(e.voices[handle & 3u].active == 1u);
    assert(e.voices[handle & 3u].envelope_q16 == 16383u);
    assert(s760_pcm_note_off_handle(&e, handle) == -1);
    assert(e.voices[handle & 3u].envelope_step_q16 == initial_step);
    assert(s760_pcm_render(&e, out, 1u) == 0);
    assert(e.voices[handle & 3u].active == 0u);
    assert(s760_pcm_active_voices(&e) == 0u);

    /* Very large rate x release products exercise the 64/32-bit
     * division path without relying on target 64-bit divide helpers. */
    s760_pcm_init(&e, UINT32_MAX, UINT32_MAX);
    handle = s760_pcm_note_on_owned(&e, &timed, 0u, 60u, 127u, 0);
    assert(handle != S760_VOICE_HANDLE_INVALID);
    assert(s760_pcm_note_off_handle(&e, handle) == 0);
    assert(e.voices[handle & 3u].envelope_step_q16 == 1u);

    /* A one-shot sample that reaches its natural end during release must
     * retire cleanly rather than remain as a silent active voice. */
    s760_pcm_init(&e, 1000u, 100u);
    handle = s760_pcm_note_on_owned(&e, &short_sample, 0u, 60u, 127u, 0);
    assert(handle != S760_VOICE_HANDLE_INVALID);
    assert(s760_pcm_render(&e, out, 2u) == 0);
    assert(s760_pcm_note_off_handle(&e, handle) == 0);
    assert(s760_pcm_active_voices(&e) == 1u);
    assert(s760_pcm_render(&e, out, 1u) == 0);
    assert(s760_pcm_active_voices(&e) == 1u);
    assert(s760_pcm_render(&e, out, 1u) == 0);
    assert(s760_pcm_active_voices(&e) == 0u);

    /* Null engines and out-of-range MIDI channels fail without mutation. */
    assert(s760_pcm_note_on(NULL, &timed, 60u, 100u, 0) == -1);
    assert(s760_pcm_note_on_owned(NULL, &timed, 0u, 60u, 100u, 0) ==
           S760_VOICE_HANDLE_INVALID);
    assert(s760_pcm_note_off_channel(NULL, 0u, 60u) == -1);
    assert(s760_pcm_note_off_channel(&e, 16u, 60u) == -1);
    assert(s760_pcm_all_notes_off_channel(&e, 16u) == -1);
    assert(s760_pcm_note_off_handle(NULL, 1u) == -1);
    assert(s760_pcm_pitch_step(UINT32_MAX, 1u, 120u, 60u, 0) == 0u);

    s760_pcm_init(&e, 0u, 4u);
    assert(s760_pcm_note_on(&e, &timed, 60u, 100u, 0) == -1);
    assert(s760_pcm_note_off_channel(&e, 0u, 60u) == -1);
    assert(s760_pcm_all_notes_off_channel(&e, 0u) == -1);
}

static void test_silence_and_saturation(void)
{
    s760_pcm_engine_t e;
    int32_t out[4];
    int16_t loud[] = {INT16_MAX, INT16_MAX, INT16_MAX, INT16_MAX};
    s760_pcm_sample_t loud_sample = {loud, 4u, 48000u, 0u, 0u, 60u, 0, 0u};
    s760_pcm_init(&e, 48000u, 10u);
    assert(s760_pcm_render(&e, out, 2u) == 0);
    assert(out[0] == 0 && out[1] == 0 && out[2] == 0 && out[3] == 0);
    assert(s760_pcm_note_on(&e, &loud_sample, 60u, 127u, 0) >= 0);
    assert(s760_pcm_note_on(&e, &loud_sample, 60u, 127u, 0) >= 0);
    s760_pcm_render(&e, out, 2u);
    assert(out[0] == INT16_MAX && out[1] == INT16_MAX);
}



static void test_q32_interpolation_signed_truncation(void)
{
    static const int16_t positive_pcm[2] = {0, 2001};
    static const int16_t negative_pcm[2] = {0, -2001};
    const s760_pcm_sample_t positive = {
        positive_pcm, 2u, 48000u, 0u, 0u, 60u, 0, 0u
    };
    const s760_pcm_sample_t negative = {
        negative_pcm, 2u, 48000u, 0u, 0u, 60u, 0, 0u
    };
    s760_pcm_engine_t e;
    int32_t out[2];

    s760_pcm_init(&e, 48000u, 10u);
    assert(s760_pcm_note_on(&e, &positive, 60u, 127u, 0) == 0);
    e.voices[0].phase_q32 = UINT64_C(0x80000000);
    assert(s760_pcm_render(&e, out, 1u) == 0);
    /* +2001 * 0.5 truncates to +1000, not +1001. */
    assert(out[0] == 1000 && out[1] == 1000);

    s760_pcm_init(&e, 48000u, 10u);
    assert(s760_pcm_note_on(&e, &negative, 60u, 127u, 0) == 0);
    e.voices[0].phase_q32 = UINT64_C(0x80000000);
    assert(s760_pcm_render(&e, out, 1u) == 0);
    /* -2001 * 0.5 truncates toward zero to -1000. */
    assert(out[0] == -1000 && out[1] == -1000);
}

static void test_fractional_pitch_and_right_pan(void)
{
    s760_pcm_engine_t e;
    int32_t out[4];
    s760_pcm_init(&e, 48000u, 10u);
    assert(s760_pcm_note_on(&e, &sample, 61u, 127u, 63) >= 0);
    assert(s760_pcm_render(&e, out, 2u) == 0);
    assert(out[2] > 0 && out[2] < 30);
    assert(out[3] > 1000 && out[3] < 1100);
}

static void test_render_bounds(void)
{
    s760_pcm_engine_t e;
    int32_t out[2] = {123, 456};
    s760_pcm_init(&e, 48000u, 10u);
    assert(s760_pcm_note_on(&e, &sample, 60u, 100u, 0) >= 0);
    {
        const uint64_t phase_before = e.voices[0].phase_q32;
        assert(s760_pcm_render(&e, out, 0u) == 0);
        assert(out[0] == 123 && out[1] == 456);
        assert(e.voices[0].phase_q32 == phase_before);
        assert(e.voices[0].active == 1u);
    }
    assert(s760_pcm_render(&e, out, S760_PCM_MAX_RENDER_FRAMES + 1u) == -1);
    assert(out[0] == 123 && out[1] == 456);
    assert(s760_pcm_render(&e, NULL, 0u) == -1);
    assert(s760_pcm_render(&e, NULL, 1u) == -1);
}

int main(void)
{
    test_validation();
    test_pitch();
    test_fine_tune_accuracy();
    test_render_loop_and_pan();
    test_release_and_all_notes_off();
    test_voice_steal_and_invalid_start();
    test_silence_and_saturation();
    test_render_bounds();
    test_fractional_pitch_and_right_pan();
    test_voice_age_counter_wrap();
    test_channel_fifo_and_handles();
    test_channel_all_notes_off_and_release_idempotence();
    test_release_timing_and_invalid_boundaries();
    test_q32_interpolation_signed_truncation();
    puts("s760_pcm: all tests passed");
    return 0;
}
