#include "../firmware/common/s760_paged_pcm.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TEST_FRAMES 513u

static uint32_t pin_trace_peak;
static uint32_t pin_trace_events;

void s760_paged_pcm_test_pin_event(const s760_page_cache_t *cache)
{
    uint32_t total = 0u;
    uint32_t i;
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i)
        total += cache->slots[i].pin_count;
    if (total > pin_trace_peak) pin_trace_peak = total;
    ++pin_trace_events;
}

typedef struct {
    s760_sample_directory_t directory;
    s760_page_cache_t cache;
    s760_page_request_queue_t queue;
    s760_paged_pcm_source_t source;
    s760_paged_pcm_sample_t sample;
    uint8_t payload0[S760_PAGE_CACHE_PAYLOAD_BYTES];
    uint8_t payload1[2u];
} fixture_t;

static void put_i16le(uint8_t *p, int16_t value)
{
    uint16_t u = (uint16_t)value;
    p[0] = (uint8_t)u;
    p[1] = (uint8_t)(u >> 8);
}

static void fixture_init(fixture_t *f)
{
    uint32_t i;
    memset(f, 0, sizeof *f);
    f->directory.sample_count = 1u;
    f->directory.page_count = 2u;
    f->directory.samples[0].sample_id = 42u;
    f->directory.samples[0].first_page_index = 0u;
    f->directory.samples[0].sample_page_count = 2u;
    f->directory.samples[0].total_frames = TEST_FRAMES;
    f->directory.samples[0].sample_rate_hz = 48000u;
    f->directory.samples[0].root_key = 60u;
    f->directory.pages[0].sample_id = 42u;
    f->directory.pages[0].page_index = 0u;
    f->directory.pages[0].first_frame = 0u;
    f->directory.pages[0].frame_count = 512u;
    f->directory.pages[0].payload_bytes = 1024u;
    f->directory.pages[1].sample_id = 42u;
    f->directory.pages[1].page_index = 1u;
    f->directory.pages[1].first_frame = 512u;
    f->directory.pages[1].frame_count = 1u;
    f->directory.pages[1].payload_bytes = 2u;
    for (i = 0u; i < 512u; ++i) {
        int16_t value = (int16_t)((int32_t)i - 256);
        put_i16le(&f->payload0[i * 2u], value);
    }
    put_i16le(&f->payload0[511u * 2u], 1000);
    put_i16le(f->payload1, -1000);
    f->directory.pages[0].payload_crc32 =
        s760_sample_directory_crc32(f->payload0, sizeof f->payload0);
    f->directory.pages[1].payload_crc32 =
        s760_sample_directory_crc32(f->payload1, sizeof f->payload1);
    s760_page_cache_init(&f->cache, 7u);
    s760_page_request_queue_init(&f->queue);
    f->source.directory = &f->directory;
    f->source.cache = &f->cache;
    f->source.queue = &f->queue;
    assert(s760_paged_pcm_sample_from_directory(&f->directory, 7u, 42u,
                                                 &f->sample) == 0);
}

static void load_page(fixture_t *f, uint32_t page_index)
{
    const s760_sample_directory_page_t *page = &f->directory.pages[page_index];
    const uint8_t *payload = page_index == 0u ? f->payload0 : f->payload1;
    uint8_t slot;
    uint32_t token;
    int created;
    assert(s760_page_cache_reserve(&f->cache, 7u, 42u, page_index,
        page->payload_bytes, page->payload_crc32, &slot, &token, &created) ==
        S760_PAGE_CACHE_OK);
    assert(created == 1);
    assert(s760_page_cache_complete(&f->cache, slot, 7u, token, payload,
        page->payload_bytes) == S760_PAGE_CACHE_OK);
}

static void init_engine(fixture_t *f, s760_paged_pcm_engine_t *engine,
                        uint32_t release_ms)
{
    s760_paged_pcm_init(engine, &f->source, 48000u, release_ms);
}

static void test_cross_page_interpolation_and_retirement(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    int32_t output[2];
    fixture_init(&f);
    load_page(&f, 0u);
    load_page(&f, 1u);
    init_engine(&f, &engine, 120u);
    assert(s760_paged_pcm_note_on(&engine, &f.sample, 60u, 127u, 0) == 0);
    engine.voices[0].phase_q32 = (UINT64_C(511) << 32) | UINT64_C(0x80000000);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    /* 1000 and -1000 at half phase interpolate to zero. */
    assert(output[0] == 0 && output[1] == 0);
    assert(f.cache.slots[0].pin_count == 0u);
    assert(f.cache.slots[1].pin_count == 1u);
    engine.voices[0].phase_q32 = (uint64_t)TEST_FRAMES << 32;
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_paged_pcm_active_voices(&engine) == 0u);
    assert(f.cache.slots[1].pin_count == 0u);
}

static void test_missing_page_silence_and_single_request(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    int32_t output[2];
    s760_page_request_t request;
    fixture_init(&f);
    load_page(&f, 0u);
    init_engine(&f, &engine, 120u);
    assert(s760_paged_pcm_note_on(&engine, &f.sample, 60u, 127u, 0) == 0);
    engine.voices[0].phase_q32 = (UINT64_C(511) << 32) | UINT64_C(0x80000000);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(output[0] == 0 && output[1] == 0);
    assert(f.cache.slots[0].pin_count == 1u);
    assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 1u);
    assert(request.generation == 7u && request.sample_id == 42u &&
           request.page_index == 1u);
    /* The next frame is still missing. A latched request is not duplicated. */
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(output[0] == 0 && output[1] == 0);
    assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 0u);
    assert(f.cache.slots[0].pin_count == 0u);
}

static void test_release_tail_keeps_pin_until_retirement(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    int32_t output[2];
    uint32_t handle;
    fixture_init(&f);
    load_page(&f, 0u);
    s760_paged_pcm_init(&engine, &f.source, 1000u, 2u);
    handle = s760_paged_pcm_note_on_owned(&engine, &f.sample, 2u, 60u, 127u, 0);
    assert(handle != S760_PAGED_PCM_VOICE_HANDLE_INVALID);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(f.cache.slots[0].pin_count == 1u);
    assert(s760_paged_pcm_note_off_handle(&engine, handle) == 0);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_paged_pcm_active_voices(&engine) == 1u);
    assert(f.cache.slots[0].pin_count == 1u);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_paged_pcm_active_voices(&engine) == 0u);
    assert(f.cache.slots[0].pin_count == 0u);
    assert(s760_paged_pcm_note_off_handle(&engine, handle) == -1);
}

static void test_voice_steal_releases_victim_pin(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    int32_t output[8];
    uint32_t i;
    fixture_init(&f);
    load_page(&f, 0u);
    init_engine(&f, &engine, 120u);
    for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i)
        assert(s760_paged_pcm_note_on(&engine, &f.sample, (uint8_t)(60u + i),
                                      127u, 0) >= 0);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(f.cache.slots[0].pin_count == S760_PAGED_PCM_MAX_VOICES);
    assert(s760_paged_pcm_note_on(&engine, &f.sample, 72u, 127u, 0) >= 0);
    assert(engine.stats.voice_steals == 1u);
    assert(f.cache.slots[0].pin_count == S760_PAGED_PCM_MAX_VOICES - 1u);
}

static void test_contiguous_output_parity(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t paged;
    s760_pcm_engine_t contiguous;
    s760_pcm_sample_t sample;
    int32_t paged_out[128], contiguous_out[128];
    int16_t pcm[TEST_FRAMES];
    uint32_t i;
    fixture_init(&f);
    load_page(&f, 0u);
    load_page(&f, 1u);
    for (i = 0u; i < 512u; ++i)
        pcm[i] = (int16_t)((int32_t)i - 256);
    pcm[512] = -1000;
    sample.pcm = pcm;
    sample.frames = TEST_FRAMES;
    sample.sample_rate_hz = 48000u;
    sample.loop_start = 0u;
    sample.loop_end = 0u;
    sample.root_key = 60u;
    sample.fine_tune_cents = 0;
    sample.loop_enabled = 0u;
    init_engine(&f, &paged, 120u);
    s760_pcm_init(&contiguous, 48000u, 120u);
    assert(s760_paged_pcm_note_on(&paged, &f.sample, 60u, 100u, -12) == 0);
    assert(s760_pcm_note_on(&contiguous, &sample, 60u, 100u, -12) == 0);
    assert(s760_paged_pcm_render(&paged, paged_out, 64u) == 0);
    assert(s760_pcm_render(&contiguous, contiguous_out, 64u) == 0);
    assert(memcmp(paged_out, contiguous_out, sizeof paged_out) == 0);
    assert(f.cache.slots[0].pin_count == 1u);
}


static void test_partial_final_page_clamps_last_interpolation_frame(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    int32_t output[2];
    fixture_init(&f);
    load_page(&f, 0u);
    load_page(&f, 1u);
    init_engine(&f, &engine, 120u);
    assert(s760_paged_pcm_note_on(&engine, &f.sample, 60u, 127u, 0) == 0);
    engine.voices[0].phase_q32 = (uint64_t)512u << 32;
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(output[0] == -1000 && output[1] == -1000);
    assert(s760_paged_pcm_active_voices(&engine) == 0u);
    assert(f.cache.slots[1].pin_count == 0u);
}

static void test_phase_overflow_retires_and_releases_pin(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    int32_t output[2];
    fixture_init(&f);
    load_page(&f, 0u);
    init_engine(&f, &engine, 120u);
    assert(s760_paged_pcm_note_on(&engine, &f.sample, 60u, 127u, 0) == 0);
    engine.voices[0].phase_q32 = UINT64_C(0x00000000FFFFFFFF);
    engine.voices[0].step_q32 = UINT64_MAX;
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_paged_pcm_active_voices(&engine) == 0u);
    assert(f.cache.slots[0].pin_count == 0u);
}


static void test_release_tail_advances_during_page_miss(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    int32_t output[2];
    uint32_t handle;
    s760_page_request_t request;
    fixture_init(&f);
    s760_paged_pcm_init(&engine, &f.source, 1000u, 2u);
    handle = s760_paged_pcm_note_on_owned(&engine, &f.sample, 1u, 60u, 127u, 0);
    assert(handle != S760_PAGED_PCM_VOICE_HANDLE_INVALID);
    assert(s760_paged_pcm_note_off_handle(&engine, handle) == 0);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(output[0] == 0 && output[1] == 0);
    assert(s760_paged_pcm_active_voices(&engine) == 1u);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_paged_pcm_active_voices(&engine) == 0u);
    assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 1u);
    assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 0u);
}

static void test_terminal_page_failure_is_voice_scoped_and_recoverable(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    s760_page_request_t request;
    int32_t output[2];
    uint8_t slot;
    uint32_t token;
    int created;

    fixture_init(&f);
    s760_paged_pcm_init(&engine, &f.source, 48000u, 120u);
    assert(s760_paged_pcm_note_on(&engine, &f.sample, 60u, 127u, 0) == 0);
    engine.voices[0].phase_q32 = (uint64_t)512u << 32;
    engine.voices[0].step_q32 = 0u;
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 1u);
    assert(request.sample_id == 42u && request.page_index == 1u);

    /* Model a consumer that exhausted storage retries and published FAILED. */
    assert(s760_page_cache_reserve(&f.cache, 7u, 42u, 1u,
        f.directory.pages[1].payload_bytes,
        f.directory.pages[1].payload_crc32, &slot, &token, &created) ==
        S760_PAGE_CACHE_OK);
    assert(created == 1);
    assert(s760_page_cache_fail_terminal(&f.cache, slot, 7u, token) ==
        S760_PAGE_CACHE_OK);

    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(engine.voices[0].request_failed == 1u);
    assert(s760_page_request_queue_is_empty(&f.queue));

    /* A new voice may explicitly request the failed page again. */
    assert(s760_paged_pcm_note_on(&engine, &f.sample, 64u, 127u, 0) == 1);
    engine.voices[1].phase_q32 = (uint64_t)512u << 32;
    engine.voices[1].step_q32 = 0u;
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 1u);
    assert(request.sample_id == 42u && request.page_index == 1u);

    /* The fresh reserve replaces FAILED with LOADING and publishes READY. */
    assert(s760_page_cache_reserve(&f.cache, 7u, 42u, 1u,
        f.directory.pages[1].payload_bytes,
        f.directory.pages[1].payload_crc32, &slot, &token, &created) ==
        S760_PAGE_CACHE_OK);
    assert(created == 1);
    assert(s760_page_cache_complete(&f.cache, slot, 7u, token,
        f.payload1, sizeof f.payload1) == S760_PAGE_CACHE_OK);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(engine.voices[0].request_failed == 0u);
    assert(f.cache.slots[slot].state == S760_PAGE_CACHE_READY);
}


static void test_cache_full_notification_applies_voice_cooldown_and_recovers(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    s760_page_request_t request;
    int32_t output[2];
    uint8_t slot;
    uint32_t token;
    int created;
    fixture_init(&f);
    s760_paged_pcm_init(&engine, &f.source, 48000u, 120u);
    assert(s760_paged_pcm_note_on(&engine, &f.sample, 60u, 127u, 0) == 0);
    engine.voices[0].phase_q32 = (uint64_t)512u << 32;
    engine.voices[0].step_q32 = 0u;
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(engine.voices[0].request_latched == 1u);
    assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 1u);
    /* A second voice is waiting on a different page and must not inherit the
     * first voice's retry cooldown. */
    assert(s760_paged_pcm_note_on(&engine, &f.sample, 64u, 127u, 0) == 1);
    engine.voices[1].phase_q32 = 0u;
    engine.voices[1].step_q32 = 0u;

    /* A cache-full notification releases the latch but imposes a per-voice
     * cooldown, preventing a request on every render while capacity is full. */
    assert(s760_page_failure_publish_main(&f.queue, 7u, 42u, 1u) == 1);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(engine.voices[0].request_latched == 0u);
    assert(engine.voices[0].request_cooldown_renders ==
           S760_PAGED_PCM_REQUEST_RETRY_COOLDOWN_RENDERS);
    /* Voice 1 can still publish its independent page-0 request immediately. */
    assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 1u);
    assert(request.sample_id == 42u && request.page_index == 0u);
    assert(s760_page_request_queue_is_empty(&f.queue));
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_page_request_queue_is_empty(&f.queue));
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_page_request_queue_is_empty(&f.queue));
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_page_request_queue_is_empty(&f.queue));

    /* Once the cooldown expires, the voice retries without blocking others. */
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 1u);
    assert(request.generation == 7u && request.sample_id == 42u &&
           request.page_index == 1u);
    assert(engine.voices[0].request_latched == 1u);

    /* Persistent cache-full repeats are also rate-limited, not just the first
     * failure. The same voice waits four complete render calls again. */
    assert(s760_page_failure_publish_main(&f.queue, 7u, 42u, 1u) == 1);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(engine.voices[0].request_cooldown_renders ==
           S760_PAGED_PCM_REQUEST_RETRY_COOLDOWN_RENDERS);
    assert(s760_page_request_queue_is_empty(&f.queue));
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_page_request_queue_is_empty(&f.queue));
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_page_request_queue_is_empty(&f.queue));
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_page_request_queue_is_empty(&f.queue));
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 1u);
    assert(request.sample_id == 42u && request.page_index == 1u);

    /* Simulate the slot becoming available and the page loading successfully. */
    assert(s760_page_cache_reserve(&f.cache, 7u, 42u, 1u,
        f.directory.pages[1].payload_bytes,
        f.directory.pages[1].payload_crc32, &slot, &token, &created) ==
        S760_PAGE_CACHE_OK);
    assert(created == 1);
    assert(s760_page_cache_complete(&f.cache, slot, 7u, token,
        f.payload1, sizeof f.payload1) == S760_PAGE_CACHE_OK);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(engine.voices[0].request_valid == 0u);
    assert(engine.voices[0].request_latched == 0u);
    assert(f.cache.slots[slot].state == S760_PAGE_CACHE_READY);
}

static void test_all_cache_slots_pinned_retry_storm_is_bounded(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    s760_page_cache_handle_t handles[S760_PAGE_CACHE_SLOT_COUNT];
    s760_page_request_t request;
    int32_t output[2];
    uint32_t i;
    uint32_t cycle;
    uint32_t requests = 0u;

    fixture_init(&f);

    /* Occupy and pin every cache slot with unrelated READY pages. */
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i) {
        uint8_t slot;
        uint32_t token;
        int created;
        assert(s760_page_cache_reserve(&f.cache, 7u, 100u + i, 0u,
            sizeof f.payload0,
            s760_sample_directory_crc32(f.payload0, sizeof f.payload0),
            &slot, &token, &created) == S760_PAGE_CACHE_OK);
        assert(created == 1);
        assert(s760_page_cache_complete(&f.cache, slot, 7u, token,
            f.payload0, sizeof f.payload0) == S760_PAGE_CACHE_OK);
        assert(s760_page_cache_pin(&f.cache, slot, &handles[i]) ==
               S760_PAGE_CACHE_OK);
    }

    init_engine(&f, &engine, 48000u);
    assert(s760_paged_pcm_note_on(&engine, &f.sample, 60u, 127u, 0) == 0);
    engine.voices[0].phase_q32 = (uint64_t)512u << 32;
    engine.voices[0].step_q32 = 0u;

    /* With all slots pinned, every consumer reserve fails. Across 100
     * sustained-full cycles, the voice may retry only once per cooldown. */
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 1u);
    assert(request.sample_id == 42u && request.page_index == 1u);

    for (cycle = 0u; cycle < 100u; ++cycle) {
        uint8_t slot;
        uint32_t token;
        int created;

        assert(s760_page_cache_reserve(&f.cache, request.generation,
            request.sample_id, request.page_index,
            f.directory.pages[1].payload_bytes,
            f.directory.pages[1].payload_crc32,
            &slot, &token, &created) == S760_PAGE_CACHE_ERR_FULL);
        assert(s760_page_failure_publish_main(&f.queue, request.generation,
            request.sample_id, request.page_index) == 1);
        assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
        assert(engine.voices[0].request_cooldown_renders ==
               S760_PAGED_PCM_REQUEST_RETRY_COOLDOWN_RENDERS);
        assert(s760_page_request_queue_is_empty(&f.queue));

        assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
        assert(s760_page_request_queue_is_empty(&f.queue));
        assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
        assert(s760_page_request_queue_is_empty(&f.queue));
        assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
        assert(s760_page_request_queue_is_empty(&f.queue));

        assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
        assert(s760_page_request_queue_drain(&f.queue, &request, 1u, 1u) == 1u);
        assert(request.sample_id == 42u && request.page_index == 1u);
        ++requests;
    }

    assert(requests == 100u);
    assert(s760_page_request_queue_is_empty(&f.queue));
    assert(s760_paged_pcm_active_voices(&engine) == 1u);
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i) {
        assert(f.cache.slots[i].state == S760_PAGE_CACHE_READY);
        assert(f.cache.slots[i].pin_count == 1u);
        assert(s760_page_cache_unpin(&f.cache, &handles[i]) ==
               S760_PAGE_CACHE_OK);
    }
}


static void test_all_voices_cross_page_transition_preserves_pin_ownership(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    int32_t output[8];
    uint32_t i;

    fixture_init(&f);
    load_page(&f, 0u);
    load_page(&f, 1u);
    init_engine(&f, &engine, 1u);

    for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i) {
        assert(s760_paged_pcm_note_on(&engine, &f.sample,
            (uint8_t)(60u + i), 127u, 0) == (int)i);
        engine.voices[i].phase_q32 =
            (UINT64_C(511) << 32) | UINT64_C(0x80000000);
    }

    /* Every voice crosses the same page boundary in one render call.
     * Each must acquire the adjacent page before releasing its old pin. */
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_paged_pcm_active_voices(&engine) ==
           S760_PAGED_PCM_MAX_VOICES);
    assert(f.cache.slots[0].pin_count == 0u);
    assert(f.cache.slots[1].pin_count == S760_PAGED_PCM_MAX_VOICES);

    /* Retiring all voices must release every migrated pin exactly once. */
    s760_paged_pcm_all_notes_off(&engine);
    while (s760_paged_pcm_active_voices(&engine) != 0u)
        assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(f.cache.slots[0].pin_count == 0u);
    assert(f.cache.slots[1].pin_count == 0u);
}

static void test_stale_current_page_plus_two_interpolation_pages_peaks_at_six_pins(void)
{
    static s760_sample_directory_t directory;
    static s760_page_cache_t cache;
    static s760_page_request_queue_t queue;
    static uint8_t payloads[S760_SAMPLE_DIRECTORY_MAX_PAGES][2];
    s760_paged_pcm_source_t source;
    s760_paged_pcm_sample_t sample;
    s760_paged_pcm_engine_t engine;
    int32_t output[2];
    uint32_t i, phase_page;
    uint8_t later_page_slot = S760_PAGE_CACHE_INVALID_SLOT;
    uint8_t later_next_slot = S760_PAGE_CACHE_INVALID_SLOT;

    memset(&directory, 0, sizeof directory);
    directory.sample_count = 1u;
    directory.page_count = S760_SAMPLE_DIRECTORY_MAX_PAGES;
    directory.samples[0].sample_id = 42u;
    directory.samples[0].first_page_index = 0u;
    directory.samples[0].sample_page_count = S760_SAMPLE_DIRECTORY_MAX_PAGES;
    directory.samples[0].total_frames = S760_SAMPLE_DIRECTORY_MAX_PAGES;
    directory.samples[0].sample_rate_hz = 192000u;
    directory.samples[0].root_key = 0u;
    directory.samples[0].fine_tune_cents = 100;
    for (i = 0u; i < S760_SAMPLE_DIRECTORY_MAX_PAGES; ++i) {
        s760_sample_directory_page_t *page = &directory.pages[i];
        put_i16le(payloads[i], (int16_t)i);
        page->sample_id = 42u;
        page->page_index = i;
        page->first_frame = i;
        page->storage_offset = i * 2u;
        page->frame_count = 1u;
        page->payload_bytes = 2u;
        page->payload_crc32 =
            s760_sample_directory_crc32(payloads[i], sizeof payloads[i]);
    }
    s760_page_cache_init(&cache, 7u);
    s760_page_request_queue_init(&queue);
    source.directory = &directory;
    source.cache = &cache;
    source.queue = &queue;
    assert(s760_paged_pcm_sample_from_directory(&directory, 7u, 42u,
                                                 &sample) == 0);

    /* Load the first two one-frame pages. All four voices first cross from
     * page 0 to page 1, so each retains a page-1 pin after this render. */
    for (i = 0u; i < 2u; ++i) {
        uint8_t slot;
        uint32_t token;
        int created;
        assert(s760_page_cache_reserve(&cache, 7u, 42u, i,
            directory.pages[i].payload_bytes,
            directory.pages[i].payload_crc32, &slot, &token, &created) ==
            S760_PAGE_CACHE_OK);
        assert(created == 1);
        assert(s760_page_cache_complete(&cache, slot, 7u, token,
            payloads[i], sizeof payloads[i]) == S760_PAGE_CACHE_OK);
    }

    s760_paged_pcm_init(&engine, &source, 44100u, 1u);
    for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i)
        assert(s760_paged_pcm_note_on(&engine, &sample, 60u, 127u, 0) ==
               (int)i);

    /* Candidate Dinghy target rate: 44.1 kHz. Maximum validated pitch ratio:
     * +60 semitones and +100 cents. One render skips many one-frame pages. */
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    phase_page = (uint32_t)(engine.voices[0].phase_q32 >> 32);
    assert(phase_page > 2u && phase_page + 1u < sample.page_count);
    assert(cache.slots[1].pin_count == S760_PAGED_PCM_MAX_VOICES);

    /* Make the two pages required by the next interpolation pair READY. */
    for (i = phase_page; i <= phase_page + 1u; ++i) {
        uint8_t slot;
        uint32_t token;
        int created;
        assert(s760_page_cache_reserve(&cache, 7u, 42u, i,
            directory.pages[i].payload_bytes,
            directory.pages[i].payload_crc32, &slot, &token, &created) ==
            S760_PAGE_CACHE_OK);
        assert(created == 1);
        if (i == phase_page) later_page_slot = slot;
        else later_next_slot = slot;
        assert(s760_page_cache_complete(&cache, slot, 7u, token,
            payloads[i], sizeof payloads[i]) == S760_PAGE_CACHE_OK);
    }
    assert(later_page_slot != S760_PAGE_CACHE_INVALID_SLOT);
    assert(later_next_slot != S760_PAGE_CACHE_INVALID_SLOT);

    /* Each voice still owns page 1, while the current voice needs two
     * different later pages. The renderer must peak at 4 + 2 = 6 pins. */
    pin_trace_peak = 0u;
    pin_trace_events = 0u;
    s760_paged_pcm_test_pin_event(&cache);
    assert(pin_trace_peak == S760_PAGED_PCM_MAX_VOICES);
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(pin_trace_peak == S760_PAGED_PCM_MAX_VOICES + 2u);
    assert(pin_trace_events >= 4u);
    assert(cache.slots[1].pin_count == 0u);
    assert(cache.slots[later_page_slot].pin_count == 0u);
    assert(cache.slots[later_next_slot].pin_count ==
           S760_PAGED_PCM_MAX_VOICES);

    /* Retire all voices and verify every cache slot has zero pins. */
    for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i)
        engine.voices[i].phase_q32 = (uint64_t)sample.total_frames << 32;
    assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
    assert(s760_paged_pcm_active_voices(&engine) == 0u);
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i)
        assert(cache.slots[i].pin_count == 0u);
}

static void test_bounded_render_division_preserves_int16_endpoints(void)
{
    fixture_t f;
    s760_paged_pcm_engine_t engine;
    int32_t output[2];
    const int16_t endpoints[2] = { INT16_MIN, INT16_MAX };
    uint32_t i;

    for (i = 0u; i < 2u; ++i) {
        fixture_init(&f);
        put_i16le(f.payload0, endpoints[i]);
        f.directory.pages[0].payload_crc32 =
            s760_sample_directory_crc32(f.payload0, sizeof f.payload0);
        load_page(&f, 0u);
        init_engine(&f, &engine, 120u);
        assert(s760_paged_pcm_note_on(&engine, &f.sample, 60u, 127u, 0) == 0);
        assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
        assert(output[0] == endpoints[i] && output[1] == endpoints[i]);
        engine.voices[0].phase_q32 = (uint64_t)f.sample.total_frames << 32;
        assert(s760_paged_pcm_render(&engine, output, 1u) == 0);
        assert(f.cache.slots[0].pin_count == 0u);
    }
}

int main(void)
{
    test_cross_page_interpolation_and_retirement();
    test_partial_final_page_clamps_last_interpolation_frame();
    test_phase_overflow_retires_and_releases_pin();
    test_missing_page_silence_and_single_request();
    test_release_tail_keeps_pin_until_retirement();
    test_release_tail_advances_during_page_miss();
    test_voice_steal_releases_victim_pin();
    test_contiguous_output_parity();
    test_terminal_page_failure_is_voice_scoped_and_recoverable();
    test_cache_full_notification_applies_voice_cooldown_and_recovers();
    test_all_cache_slots_pinned_retry_storm_is_bounded();
    test_all_voices_cross_page_transition_preserves_pin_ownership();
    test_stale_current_page_plus_two_interpolation_pages_peaks_at_six_pins();
    test_bounded_render_division_preserves_int16_endpoints();
    puts("S-760 paged PCM G3 tests: PASS");
    return 0;
}
