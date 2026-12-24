#include "../firmware/common/s760_pcm_queue.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static const int16_t pcm[] = {1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000};
static const s760_pcm_sample_t sample = {
    pcm, 8u, 48000u, 0u, 0u, 60u, 0, 0u
};

static void test_order_and_bounded_drain(void)
{
    s760_pcm_queue_t q;
    s760_pcm_engine_t e;
    int32_t out[16];
    s760_pcm_queue_init(&q);
    s760_pcm_init(&e, 48000u, 4u);
    assert(s760_pcm_queue_note_on(&q, &sample, 2u, 60u, 100u, 0));
    assert(s760_pcm_queue_note_off(&q, 2u, 60u));
    assert(s760_pcm_queue_drain(&q, &e, 1u) == 1u);
    assert(s760_pcm_active_voices(&e) == 1u);
    assert(q.tail != q.head);
    assert(s760_pcm_queue_drain(&q, &e, 1u) == 1u);
    assert(e.voices[0].releasing == 1u);
    assert(s760_pcm_queue_drain(&q, &e, 1u) == 0u);
    assert(s760_pcm_render(&e, out, 4u) == 0);
    assert(s760_pcm_active_voices(&e) == 0u);
}

static void test_wraparound(void)
{
    s760_pcm_queue_t q;
    s760_pcm_engine_t e;
    uint32_t i;
    s760_pcm_queue_init(&q);
    s760_pcm_init(&e, 48000u, 4u);
    for (i = 0u; i < 40u; ++i) {
        assert(s760_pcm_queue_all_notes_off(&q));
        assert(s760_pcm_queue_drain(&q, &e, 1u) == 1u);
    }
    assert(q.head == q.tail);
    assert(q.overflow_count == 0u);
}

static void test_overflow_fails_closed_and_discards_stale_notes(void)
{
    s760_pcm_queue_t q;
    s760_pcm_engine_t e;
    uint32_t i;
    s760_pcm_queue_init(&q);
    s760_pcm_init(&e, 48000u, 4u);
    assert(s760_pcm_queue_note_on(&q, &sample, 0u, 60u, 100u, 0));
    assert(s760_pcm_queue_drain(&q, &e, 1u) == 1u);
    assert(s760_pcm_active_voices(&e) == 1u);
    for (i = 0u; i < S760_PCM_QUEUE_CAPACITY - 1u; ++i)
        assert(s760_pcm_queue_note_on(&q, &sample, 0u, (uint8_t)(61u + i),
                                      100u, 0));
    assert(!s760_pcm_queue_note_off(&q, 0u, 60u));
    assert(q.resync_requested == 1u);
    assert(q.overflow_count == 1u);
    assert(s760_pcm_queue_drain(&q, &e, 1u) == 0u);
    assert(q.head == q.tail);
    assert(q.resync_requested == 0u);
    assert(s760_pcm_active_voices(&e) == 1u); /* release tail remains active */
    {
        int32_t out[16];
        assert(s760_pcm_render(&e, out, 4u) == 0);
        assert(s760_pcm_active_voices(&e) == 0u);
    }
    assert(s760_pcm_queue_note_on(&q, &sample, 0u, 72u, 100u, 0));
    assert(s760_pcm_queue_drain(&q, &e, 1u) == 1u);
    assert(s760_pcm_active_voices(&e) == 1u);
}

static void test_invalid_commands_rejected(void)
{
    s760_pcm_queue_t q;
    s760_pcm_queue_init(&q);
    assert(!s760_pcm_queue_note_on(&q, 0, 0u, 60u, 100u, 0));
    assert(!s760_pcm_queue_note_on(&q, &sample, 16u, 60u, 100u, 0));
    assert(!s760_pcm_queue_note_on(&q, &sample, 0u, 60u, 0u, 0));
    assert(!s760_pcm_queue_note_off(&q, 16u, 60u));
}

int main(void)
{
    test_order_and_bounded_drain();
    test_wraparound();
    test_overflow_fails_closed_and_discards_stale_notes();
    test_invalid_commands_rejected();
    puts("S-760 PCM command queue tests: PASS");
    return 0;
}
