#include "s760_paged_pcm.h"

#include <limits.h>
#include <stddef.h>

#define Q16_MAX UINT32_C(65535)
#define PAN_FULL 64
#define HANDLE_SLOT_BITS 2u
#define HANDLE_SLOT_MASK ((UINT32_C(1) << HANDLE_SLOT_BITS) - 1u)
#define HANDLE_GENERATION_MASK (UINT32_MAX >> HANDLE_SLOT_BITS)

#ifdef S760_PAGED_PCM_TEST_HOOK
extern void s760_paged_pcm_test_pin_event(const s760_page_cache_t *cache);
#define PAGED_PCM_PIN_TEST_EVENT(cache) s760_paged_pcm_test_pin_event((cache))
#else
#define PAGED_PCM_PIN_TEST_EVENT(cache) ((void)0)
#endif

static void zero_bytes(void *destination, size_t bytes)
{
    uint8_t *p = (uint8_t *)destination;
    size_t i;
    for (i = 0u; i < bytes; ++i) p[i] = 0u;
}

static int age_before(uint32_t a, uint32_t b)
{
    return ((a - b) & UINT32_C(0x80000000)) != 0u;
}

static uint32_t make_voice_handle(uint32_t slot, uint32_t generation)
{
    return (generation << HANDLE_SLOT_BITS) | slot;
}

static int32_t saturate_q15(int64_t value)
{
    if (value > INT16_MAX) return INT16_MAX;
    if (value < INT16_MIN) return INT16_MIN;
    return (int32_t)value;
}

/* In the render scaler, |interpolated| <= 32768, velocity <= 127 and
 * envelope_q16 <= 65535. Their product is strictly below 2^38, so a 38-bit
 * restoring divide is sufficient and preserves the exact quotient. */
#define S760_PAGED_PCM_SCALE_NUMERATOR_MAX \
    (UINT64_C(32768) * UINT64_C(127) * UINT64_C(65535))
typedef char s760_paged_pcm_scale_numerator_must_fit_38_bits[
    (S760_PAGED_PCM_SCALE_NUMERATOR_MAX < (UINT64_C(1) << 38)) ? 1 : -1];

static uint64_t div_u38_u32(uint64_t numerator, uint32_t denominator)
{
    uint64_t quotient = 0u;
    uint32_t remainder = 0u;
    uint32_t i;
    if (denominator == 0u) return 0u;
    for (i = 38u; i > 0u; --i) {
        uint32_t carry = remainder >> 31;
        uint32_t bit = (uint32_t)((numerator >> (i - 1u)) & UINT64_C(1));
        remainder = (remainder << 1) | bit;
        quotient <<= 1;
        if (carry != 0u || remainder >= denominator) {
            remainder -= denominator;
            quotient |= UINT64_C(1);
        }
    }
    return quotient;
}

/* General 64-bit divide remains for release-duration calculation outside
 * the per-sample render scaler. */
static uint64_t div_u64_u32(uint64_t numerator, uint32_t denominator)
{
    uint64_t quotient = 0u;
    uint32_t remainder = 0u;
    uint32_t i;
    if (denominator == 0u) return 0u;
    for (i = 64u; i > 0u; --i) {
        uint32_t carry = remainder >> 31;
        uint32_t bit = (uint32_t)((numerator >> (i - 1u)) & UINT64_C(1));
        remainder = (remainder << 1) | bit;
        quotient <<= 1;
        if (carry != 0u || remainder >= denominator) {
            remainder -= denominator;
            quotient |= UINT64_C(1);
        }
    }
    return quotient;
}

static int64_t div_i38_u32(int64_t numerator, uint32_t denominator)
{
    uint64_t magnitude, quotient;
    if (numerator < 0) {
        magnitude = (uint64_t)(-(numerator + 1)) + 1u;
        quotient = div_u38_u32(magnitude, denominator);
        return -(int64_t)quotient;
    }
    return (int64_t)div_u38_u32((uint64_t)numerator, denominator);
}

static int32_t scale_delta_q32(int32_t delta, uint32_t fraction)
{
    int64_t product = (int64_t)delta * fraction;
    if (product < 0) {
        uint64_t magnitude = (uint64_t)(-(product + 1)) + 1u;
        return -(int32_t)(magnitude >> 32);
    }
    return (int32_t)((uint64_t)product >> 32);
}

static const s760_sample_directory_sample_t *find_directory_sample(
    const s760_sample_directory_t *directory, uint32_t sample_id)
{
    uint16_t lo = 0u, hi;
    if (directory == NULL || directory->sample_count >
        S760_SAMPLE_DIRECTORY_MAX_SAMPLES) return NULL;
    hi = directory->sample_count;
    while (lo < hi) {
        uint16_t mid = (uint16_t)(lo + (uint16_t)((hi - lo) / 2u));
        uint32_t id = directory->samples[mid].sample_id;
        if (id == sample_id) return &directory->samples[mid];
        if (id < sample_id) lo = (uint16_t)(mid + 1u);
        else hi = mid;
    }
    return NULL;
}

int s760_paged_pcm_sample_from_directory(
    const s760_sample_directory_t *directory, uint32_t generation,
    uint32_t sample_id, s760_paged_pcm_sample_t *sample)
{
    const s760_sample_directory_sample_t *entry;
    s760_paged_pcm_sample_t parsed;
    if (directory == NULL || sample == NULL || generation == 0u ||
        sample_id == 0u || directory->page_count >
        S760_SAMPLE_DIRECTORY_MAX_PAGES) return -1;
    entry = find_directory_sample(directory, sample_id);
    if (entry == NULL || entry->total_frames == 0u ||
        entry->sample_rate_hz == 0u || entry->sample_page_count == 0u ||
        entry->first_page_index > directory->page_count ||
        entry->sample_page_count > directory->page_count - entry->first_page_index ||
        entry->fine_tune_cents < -100 || entry->fine_tune_cents > 100)
        return -1;
    parsed.generation = generation;
    parsed.sample_id = entry->sample_id;
    parsed.first_page_index = entry->first_page_index;
    parsed.page_count = entry->sample_page_count;
    parsed.total_frames = entry->total_frames;
    parsed.sample_rate_hz = entry->sample_rate_hz;
    parsed.root_key = entry->root_key;
    parsed.fine_tune_cents = entry->fine_tune_cents;
    *sample = parsed;
    return 0;
}

static int sample_valid(const s760_paged_pcm_engine_t *engine,
                        const s760_paged_pcm_sample_t *sample)
{
    const s760_sample_directory_sample_t *entry;
    if (engine == NULL || sample == NULL || engine->source.directory == NULL ||
        engine->source.cache == NULL || engine->source.queue == NULL ||
        sample->generation == 0u || sample->sample_id == 0u ||
        sample->total_frames == 0u || sample->sample_rate_hz == 0u ||
        sample->fine_tune_cents < -100 || sample->fine_tune_cents > 100 ||
        sample->page_count == 0u ||
        sample->first_page_index > engine->source.directory->page_count ||
        sample->page_count > engine->source.directory->page_count -
                             sample->first_page_index)
        return 0;
    entry = find_directory_sample(engine->source.directory, sample->sample_id);
    if (entry == NULL || entry->first_page_index != sample->first_page_index ||
        entry->sample_page_count != sample->page_count ||
        entry->total_frames != sample->total_frames ||
        entry->sample_rate_hz != sample->sample_rate_hz ||
        entry->root_key != sample->root_key ||
        entry->fine_tune_cents != sample->fine_tune_cents)
        return 0;
    return sample->generation == engine->source.cache->active_generation;
}

static s760_paged_pcm_page_result_t acquire_page(
    const s760_paged_pcm_source_t *source,
    const s760_paged_pcm_sample_t *sample, uint32_t page_index,
    s760_paged_pcm_page_handle_t *handle)
{
    const s760_sample_directory_page_t *page;
    uint32_t global_page;
    uint32_t i;
    if (source == NULL || sample == NULL || handle == NULL ||
        source->directory == NULL || source->cache == NULL)
        return S760_PAGED_PCM_PAGE_ERROR;
    if (sample->generation != source->cache->active_generation)
        return S760_PAGED_PCM_PAGE_STALE;
    if (page_index >= sample->page_count ||
        sample->first_page_index > source->directory->page_count ||
        page_index >= source->directory->page_count - sample->first_page_index)
        return S760_PAGED_PCM_PAGE_ERROR;
    global_page = sample->first_page_index + page_index;
    page = &source->directory->pages[global_page];
    if (page->sample_id != sample->sample_id || page->page_index != page_index ||
        page->frame_count == 0u || page->payload_bytes !=
        (uint32_t)page->frame_count * 2u ||
        page->first_frame > sample->total_frames ||
        page->frame_count > sample->total_frames - page->first_frame)
        return S760_PAGED_PCM_PAGE_ERROR;

    /* Bounded eight-slot lookup. On the single-core target the main-loop
     * cache mutators are paused while this ISR-side lookup/pin executes. */
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i) {
        s760_page_cache_slot_t *slot = &source->cache->slots[i];
        uint8_t state = slot->state;
        if (state == S760_PAGE_CACHE_EMPTY ||
            slot->generation != sample->generation ||
            slot->sample_id != sample->sample_id ||
            slot->page_index != page_index)
            continue;
        if (state == S760_PAGE_CACHE_LOADING)
            return S760_PAGED_PCM_PAGE_LOADING;
        if (state == S760_PAGE_CACHE_FAILED)
            return S760_PAGED_PCM_PAGE_FAILED;
        if (state != S760_PAGE_CACHE_READY)
            return S760_PAGED_PCM_PAGE_ERROR;
        if (slot->actual_bytes != page->payload_bytes ||
            slot->actual_bytes != (uint32_t)page->frame_count * 2u ||
            slot->expected_bytes != page->payload_bytes)
            return S760_PAGED_PCM_PAGE_ERROR;
        if (s760_page_cache_pin(source->cache, (uint8_t)i,
                                &handle->cache_handle) != S760_PAGE_CACHE_OK)
            return S760_PAGED_PCM_PAGE_ERROR;
        handle->sample_id = sample->sample_id;
        handle->page_index = page_index;
        handle->valid = 1u;
        PAGED_PCM_PIN_TEST_EVENT(source->cache);
        return S760_PAGED_PCM_PAGE_READY;
    }
    return S760_PAGED_PCM_PAGE_MISSING;
}

static int handle_matches(const s760_paged_pcm_page_handle_t *handle,
                          const s760_paged_pcm_sample_t *sample,
                          uint32_t page_index)
{
    return handle != NULL && handle->valid != 0u && sample != NULL &&
        handle->sample_id == sample->sample_id &&
        handle->page_index == page_index &&
        handle->cache_handle.generation == sample->generation;
}

static int read_frame(const s760_paged_pcm_source_t *source,
                      const s760_paged_pcm_sample_t *sample,
                      const s760_paged_pcm_page_handle_t *handle,
                      uint32_t frame, int16_t *value)
{
    const s760_sample_directory_page_t *page;
    const s760_page_cache_slot_t *slot;
    uint32_t global_page, in_page, byte_offset;
    uint16_t raw;
    int32_t signed_value;
    if (source == NULL || sample == NULL || handle == NULL || value == NULL ||
        handle->valid == 0u ||
        handle->cache_handle.slot >= S760_PAGE_CACHE_SLOT_COUNT ||
        frame >= sample->total_frames ||
        handle->sample_id != sample->sample_id ||
        handle->cache_handle.generation != sample->generation ||
        handle->page_index >= sample->page_count)
        return -1;
    global_page = sample->first_page_index + handle->page_index;
    if (global_page >= source->directory->page_count) return -1;
    page = &source->directory->pages[global_page];
    slot = &source->cache->slots[handle->cache_handle.slot];
    if (slot->state != S760_PAGE_CACHE_READY ||
        slot->load_token != handle->cache_handle.load_token ||
        slot->generation != sample->generation ||
        slot->sample_id != sample->sample_id ||
        slot->page_index != handle->page_index ||
        page->sample_id != sample->sample_id ||
        page->page_index != handle->page_index ||
        frame < page->first_frame || frame - page->first_frame >= page->frame_count)
        return -1;
    in_page = frame - page->first_frame;
    byte_offset = in_page * 2u;
    if (byte_offset > slot->actual_bytes ||
        2u > slot->actual_bytes - byte_offset) return -1;
    raw = (uint16_t)((uint16_t)slot->payload[byte_offset] |
                     ((uint16_t)slot->payload[byte_offset + 1u] << 8));
    signed_value = raw >= 32768u ? (int32_t)raw - 65536 : (int32_t)raw;
    *value = (int16_t)signed_value;
    return 0;
}

static int release_page(const s760_paged_pcm_source_t *source,
                        s760_paged_pcm_page_handle_t *handle)
{
    s760_page_cache_slot_t *slot;
    s760_page_cache_result_t result;
    if (source == NULL || source->cache == NULL || handle == NULL ||
        handle->valid == 0u ||
        handle->cache_handle.slot >= S760_PAGE_CACHE_SLOT_COUNT)
        return -1;
    slot = &source->cache->slots[handle->cache_handle.slot];
    if (slot->sample_id != handle->sample_id ||
        slot->page_index != handle->page_index)
        return -1;
    result = s760_page_cache_unpin(source->cache, &handle->cache_handle);
    if (result != S760_PAGE_CACHE_OK) return -1;
    handle->valid = 0u;
    PAGED_PCM_PIN_TEST_EVENT(source->cache);
    return 0;
}

static void retire_voice(s760_paged_pcm_engine_t *engine,
                         s760_paged_pcm_voice_t *voice)
{
    if (voice == NULL || voice->active == 0u) return;
    voice->active = 0u;
    if (voice->current_page.valid != 0u)
        (void)release_page(&engine->source, &voice->current_page);
    voice->request_valid = 0u;
    voice->request_latched = 0u;
    ++engine->stats.retired_voices;
}

static void request_missing_page(s760_paged_pcm_engine_t *engine,
                                 s760_paged_pcm_voice_t *voice,
                                 uint32_t page_index)
{
    if (voice->request_valid == 0u ||
        voice->requested_page_index != page_index) {
        voice->request_valid = 1u;
        voice->requested_page_index = page_index;
        voice->request_latched = 0u;
        voice->request_failed = 0u;
        voice->request_cooldown_renders = 0u;
    }
    if (voice->request_failed != 0u || voice->request_latched != 0u ||
        voice->request_attempted != 0u || voice->request_cooldown_renders != 0u) return;
    voice->request_attempted = 1u;
    if (s760_page_request_queue_push_isr(engine->source.queue,
            voice->sample.generation, voice->sample.sample_id, page_index)) {
        voice->request_latched = 1u;
    } else {
        ++engine->stats.queue_full;
    }
}

static void retry_queue_full_once_per_render(
    s760_paged_pcm_engine_t *engine)
{
    uint32_t i;
    for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i) {
        s760_paged_pcm_voice_t *voice = &engine->voices[i];
        if (voice->active != 0u) {
            voice->request_attempted = 0u;
            if (voice->request_cooldown_renders != 0u)
                --voice->request_cooldown_renders;
            if (voice->request_valid != 0u && voice->request_latched == 0u &&
                voice->request_cooldown_renders == 0u)
                request_missing_page(engine, voice, voice->requested_page_index);
        }
    }
}

static void begin_release(s760_paged_pcm_engine_t *engine,
                          s760_paged_pcm_voice_t *voice)
{
    uint64_t total_frames;
    if (voice == NULL || voice->active == 0u || voice->releasing != 0u)
        return;
    total_frames = div_u64_u32((uint64_t)engine->output_rate_hz *
                               engine->release_ms, 1000u);
    if (total_frames == 0u) total_frames = 1u;
    voice->releasing = 1u;
    if (voice->envelope_q16 == 0u || total_frames >= voice->envelope_q16) {
        voice->envelope_step_q16 = 1u;
    } else {
        uint32_t frames = (uint32_t)total_frames;
        voice->envelope_step_q16 =
            (voice->envelope_q16 + frames - 1u) / frames;
        if (voice->envelope_step_q16 == 0u)
            voice->envelope_step_q16 = 1u;
    }
}

void s760_paged_pcm_init(s760_paged_pcm_engine_t *engine,
                         const s760_paged_pcm_source_t *source,
                         uint32_t output_rate_hz, uint32_t release_ms)
{
    if (engine == NULL) return;
    zero_bytes(engine, sizeof *engine);
    if (source != NULL) engine->source = *source;
    engine->output_rate_hz = output_rate_hz;
    engine->release_ms = release_ms == 0u ? S760_PCM_DEFAULT_RELEASE_MS : release_ms;
}

static int note_on_internal(s760_paged_pcm_engine_t *engine,
                            const s760_paged_pcm_sample_t *sample,
                            uint8_t channel, uint8_t note,
                            uint8_t velocity, int8_t pan)
{
    uint32_t i, chosen = S760_PAGED_PCM_MAX_VOICES;
    uint32_t oldest_release_age = 0u;
    uint64_t step;
    s760_paged_pcm_voice_t *voice;
    if (engine == NULL || engine->output_rate_hz == 0u ||
        !sample_valid(engine, sample) || channel > 15u ||
        velocity == 0u || pan < -64 || pan > 63)
        return -1;
    step = s760_pcm_pitch_step(sample->sample_rate_hz, engine->output_rate_hz,
                               note, sample->root_key, sample->fine_tune_cents);
    if (step == 0u) return -1;
    for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i) {
        if (engine->voices[i].active == 0u) {
            chosen = i;
            break;
        }
        if (engine->voices[i].releasing != 0u &&
            (chosen == S760_PAGED_PCM_MAX_VOICES ||
             age_before(engine->voices[i].age, oldest_release_age))) {
            chosen = i;
            oldest_release_age = engine->voices[i].age;
        }
    }
    if (chosen == S760_PAGED_PCM_MAX_VOICES) {
        chosen = 0u;
        for (i = 1u; i < S760_PAGED_PCM_MAX_VOICES; ++i)
            if (age_before(engine->voices[i].age, engine->voices[chosen].age))
                chosen = i;
    }
    voice = &engine->voices[chosen];
    if (voice->active != 0u) {
        ++engine->stats.voice_steals;
        retire_voice(engine, voice);
    }
    {
        uint32_t generation = (voice->generation + 1u) & HANDLE_GENERATION_MASK;
        if (generation == 0u) generation = 1u;
        zero_bytes(voice, sizeof *voice);
        voice->generation = generation;
    }
    voice->sample = *sample;
    voice->step_q32 = step;
    voice->note = note;
    voice->channel = channel;
    voice->velocity = velocity;
    voice->pan = pan;
    voice->active = 1u;
    voice->age = ++engine->age_counter;
    voice->envelope_q16 = Q16_MAX;
    return (int)chosen;
}

int s760_paged_pcm_note_on(s760_paged_pcm_engine_t *engine,
                           const s760_paged_pcm_sample_t *sample,
                           uint8_t note, uint8_t velocity, int8_t pan)
{
    return note_on_internal(engine, sample, 0u, note, velocity, pan);
}

uint32_t s760_paged_pcm_note_on_owned(s760_paged_pcm_engine_t *engine,
                           const s760_paged_pcm_sample_t *sample,
                           uint8_t channel, uint8_t note,
                           uint8_t velocity, int8_t pan)
{
    int slot;
    if (channel > 15u) return S760_PAGED_PCM_VOICE_HANDLE_INVALID;
    slot = note_on_internal(engine, sample, channel, note, velocity, pan);
    if (slot < 0) return S760_PAGED_PCM_VOICE_HANDLE_INVALID;
    return make_voice_handle((uint32_t)slot, engine->voices[slot].generation);
}

int s760_paged_pcm_note_off_channel(s760_paged_pcm_engine_t *engine,
                                    uint8_t channel, uint8_t note)
{
    uint32_t i, chosen = S760_PAGED_PCM_MAX_VOICES;
    if (engine == NULL || engine->output_rate_hz == 0u || channel > 15u)
        return -1;
    for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i) {
        s760_paged_pcm_voice_t *voice = &engine->voices[i];
        if (voice->active != 0u && voice->releasing == 0u &&
            voice->channel == channel && voice->note == note &&
            (chosen == S760_PAGED_PCM_MAX_VOICES ||
             age_before(voice->age, engine->voices[chosen].age)))
            chosen = i;
    }
    if (chosen == S760_PAGED_PCM_MAX_VOICES) return -1;
    begin_release(engine, &engine->voices[chosen]);
    return 0;
}

int s760_paged_pcm_note_off_handle(s760_paged_pcm_engine_t *engine,
                                   uint32_t handle)
{
    uint32_t slot, generation;
    s760_paged_pcm_voice_t *voice;
    if (engine == NULL || engine->output_rate_hz == 0u ||
        handle == S760_PAGED_PCM_VOICE_HANDLE_INVALID) return -1;
    slot = handle & HANDLE_SLOT_MASK;
    generation = handle >> HANDLE_SLOT_BITS;
    if (slot >= S760_PAGED_PCM_MAX_VOICES || generation == 0u) return -1;
    voice = &engine->voices[slot];
    if (voice->active == 0u || voice->generation != generation ||
        voice->releasing != 0u) return -1;
    begin_release(engine, voice);
    return 0;
}

int s760_paged_pcm_all_notes_off_channel(s760_paged_pcm_engine_t *engine,
                                         uint8_t channel)
{
    uint32_t i;
    int released = 0;
    if (engine == NULL || engine->output_rate_hz == 0u || channel > 15u)
        return -1;
    for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i) {
        s760_paged_pcm_voice_t *voice = &engine->voices[i];
        if (voice->active != 0u && voice->channel == channel &&
            voice->releasing == 0u) {
            begin_release(engine, voice);
            ++released;
        }
    }
    return released;
}

void s760_paged_pcm_all_notes_off(s760_paged_pcm_engine_t *engine)
{
    uint32_t i;
    if (engine == NULL) return;
    for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i)
        if (engine->voices[i].active != 0u)
            begin_release(engine, &engine->voices[i]);
}

static int get_frame_page(s760_paged_pcm_engine_t *engine,
                          s760_paged_pcm_voice_t *voice,
                          uint32_t frame,
                          s760_paged_pcm_page_handle_t **handle_out,
                          s760_paged_pcm_page_handle_t *temporary,
                          int *temporary_used, uint32_t *resolved_page_index)
{
    const s760_sample_directory_page_t *page;
    uint32_t page_index, global_page;
    s760_paged_pcm_page_result_t result;
    *temporary_used = 0;
    if (frame >= voice->sample.total_frames) return -1;
    /* S7DR page entries are contiguous and carry first_frame/frame_count.
     * Bounded binary search supports partial and nonuniform page lengths. */
    {
        uint32_t lo = 0u, hi = voice->sample.page_count;
        while (lo < hi) {
            uint32_t mid = lo + (hi - lo) / 2u;
            const s760_sample_directory_page_t *candidate =
                &engine->source.directory->pages[voice->sample.first_page_index + mid];
            if (frame < candidate->first_frame) hi = mid;
            else if (frame - candidate->first_frame >= candidate->frame_count)
                lo = mid + 1u;
            else { lo = mid; hi = mid; break; }
        }
        if (lo >= voice->sample.page_count) return -1;
        page_index = lo;
    }
    if (resolved_page_index != NULL) *resolved_page_index = page_index;
    global_page = voice->sample.first_page_index + page_index;
    page = &engine->source.directory->pages[global_page];
    if (page->sample_id != voice->sample.sample_id ||
        page->page_index != page_index || frame < page->first_frame ||
        frame - page->first_frame >= page->frame_count)
        return -1;

    if (handle_matches(&voice->current_page, &voice->sample, page_index)) {
        *handle_out = &voice->current_page;
        return 0;
    }
    result = acquire_page(&engine->source, &voice->sample, page_index, temporary);
    if (result == S760_PAGED_PCM_PAGE_READY) {
        *temporary_used = 1;
        *handle_out = temporary;
        if (voice->request_valid != 0u &&
            voice->requested_page_index == page_index) {
            voice->request_valid = 0u;
            voice->request_latched = 0u;
            voice->request_failed = 0u;
        }
        return 0;
    }
    if (result == S760_PAGED_PCM_PAGE_STALE) ++engine->stats.stale_pages;
    else if (result == S760_PAGED_PCM_PAGE_ERROR) ++engine->stats.source_errors;
    else if (result == S760_PAGED_PCM_PAGE_FAILED) {
        /* A voice that already submitted this request observes terminal
         * failure and stays quiet. A newly started voice may submit one
         * explicit fresh request, which converts FAILED back to LOADING. */
        if (voice->request_latched != 0u)
            voice->request_failed = 1u;
        else {
            ++engine->stats.page_misses;
            request_missing_page(engine, voice, page_index);
        }
    } else if (result == S760_PAGED_PCM_PAGE_MISSING) {
        ++engine->stats.page_misses;
        request_missing_page(engine, voice, page_index);
    }
    return result == S760_PAGED_PCM_PAGE_LOADING ||
           result == S760_PAGED_PCM_PAGE_MISSING ||
           result == S760_PAGED_PCM_PAGE_FAILED ? 1 : -1;
}

static void consume_page_failure_notifications(s760_paged_pcm_engine_t *engine)
{
    s760_page_request_t failure;
    uint32_t drained = 0u, i;
    if (engine == NULL || engine->source.queue == NULL) return;
    if (s760_page_failure_take_overflow_isr(engine->source.queue)) {
        /* Fail-safe on reverse-ring overflow: release all outstanding latches.
         * The normal once-per-render retry path re-enqueues bounded requests. */
        for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i) {
            s760_paged_pcm_voice_t *voice = &engine->voices[i];
            if (voice->active != 0u && voice->request_failed == 0u) {
                voice->request_latched = 0u;
                voice->request_cooldown_renders =
                    S760_PAGED_PCM_REQUEST_RETRY_COOLDOWN_RENDERS;
            }
        }
    }
    while (drained < S760_PAGE_FAILURE_QUEUE_CAPACITY &&
           s760_page_failure_pop_isr(engine->source.queue, &failure)) {
        for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i) {
            s760_paged_pcm_voice_t *voice = &engine->voices[i];
            if (voice->active != 0u && voice->request_valid != 0u &&
                voice->request_latched != 0u &&
                voice->sample.generation == failure.generation &&
                voice->sample.sample_id == failure.sample_id &&
                voice->requested_page_index == failure.page_index) {
                voice->request_latched = 0u;
                voice->request_cooldown_renders =
                    S760_PAGED_PCM_REQUEST_RETRY_COOLDOWN_RENDERS;
            }
        }
        ++drained;
    }
}

int s760_paged_pcm_render(s760_paged_pcm_engine_t *engine,
                          int32_t *out, uint32_t frames)
{
    uint32_t f, i;
    if (out == NULL || frames > S760_PCM_MAX_RENDER_FRAMES) return -1;
    zero_bytes(out, (size_t)frames * 2u * sizeof *out);
    if (engine == NULL) return 0;
    retry_queue_full_once_per_render(engine);
    consume_page_failure_notifications(engine);
    for (f = 0u; f < frames; ++f) {
        int64_t left = 0, right = 0;
        for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i) {
            s760_paged_pcm_voice_t *voice = &engine->voices[i];
            uint32_t index, next, fraction;
            s760_paged_pcm_page_handle_t first_temp, second_temp;
            s760_paged_pcm_page_handle_t *first_handle = NULL;
            s760_paged_pcm_page_handle_t *second_handle = NULL;
            int first_temp_used = 0, second_temp_used = 0;
            int16_t a, b;
            int32_t interpolated;
            int32_t scaled;
            int32_t left_gain, right_gain;
            int first_result, second_result;
            uint32_t first_page_index = 0u;

            if (voice->active == 0u) continue;
            index = (uint32_t)(voice->phase_q32 >> 32);
            if (index >= voice->sample.total_frames) {
                retire_voice(engine, voice);
                continue;
            }
            next = index + 1u;
            if (next >= voice->sample.total_frames) next = index;

            first_result = get_frame_page(engine, voice, index, &first_handle,
                                          &first_temp, &first_temp_used,
                                          &first_page_index);
            if (first_result != 0) {
                if (first_temp_used) (void)release_page(&engine->source, &first_temp);
                if (first_result < 0) {
                    ++engine->stats.source_errors;
                    retire_voice(engine, voice);
                    continue;
                }
                if (voice->current_page.valid != 0u &&
                    voice->current_page.page_index != first_page_index)
                    (void)release_page(&engine->source, &voice->current_page);
                goto advance_voice;
            }
            {
                const s760_sample_directory_page_t *first_page =
                    &engine->source.directory->pages[
                        voice->sample.first_page_index + first_handle->page_index];
                if (next >= first_page->first_frame &&
                    next - first_page->first_frame < first_page->frame_count) {
                    second_handle = first_handle;
                    second_result = 0;
                } else {
                    second_result = get_frame_page(engine, voice, next,
                        &second_handle, &second_temp, &second_temp_used, NULL);
                }
            }
            if (second_result != 0) {
                if (second_temp_used) (void)release_page(&engine->source, &second_temp);
                if (second_result < 0) {
                    if (first_temp_used) (void)release_page(&engine->source, &first_temp);
                    ++engine->stats.source_errors;
                    retire_voice(engine, voice);
                    continue;
                }
                if (first_temp_used) {
                    if (voice->current_page.valid != 0u)
                        (void)release_page(&engine->source, &voice->current_page);
                    voice->current_page = first_temp;
                    first_temp.valid = 0u;
                }
                goto advance_voice;
            }
            if (read_frame(&engine->source, &voice->sample, first_handle,
                           index, &a) != 0 ||
                read_frame(&engine->source, &voice->sample, second_handle,
                           next, &b) != 0) {
                ++engine->stats.source_errors;
                if (second_temp_used) (void)release_page(&engine->source, &second_temp);
                if (first_temp_used) (void)release_page(&engine->source, &first_temp);
                retire_voice(engine, voice);
                continue;
            }
            fraction = (uint32_t)voice->phase_q32;
            interpolated = (int32_t)a + scale_delta_q32((int32_t)b - (int32_t)a,
                                                        fraction);
            scaled = (int64_t)interpolated * voice->velocity;
            scaled = (int32_t)div_i38_u32(
                scaled * (int64_t)voice->envelope_q16,
                127u * Q16_MAX);
            left_gain = PAN_FULL - (voice->pan > 0 ? voice->pan : 0);
            right_gain = PAN_FULL + (voice->pan < 0 ? voice->pan : 0);
            left += (scaled * left_gain) / PAN_FULL;
            right += (scaled * right_gain) / PAN_FULL;

            /* If the interpolation's second frame came from the next page,
             * retain that pin as the new current page only after both reads. */
            if (second_temp_used) {
                if (first_temp_used)
                    (void)release_page(&engine->source, &first_temp);
                if (voice->current_page.valid != 0u)
                    (void)release_page(&engine->source, &voice->current_page);
                voice->current_page = second_temp;
                second_temp.valid = 0u;
            } else if (first_temp_used) {
                if (voice->current_page.valid != 0u)
                    (void)release_page(&engine->source, &voice->current_page);
                voice->current_page = first_temp;
                first_temp.valid = 0u;
            }
advance_voice:
            if (voice->active != 0u && voice->releasing != 0u) {
                if (voice->envelope_q16 <= voice->envelope_step_q16) {
                    voice->envelope_q16 = 0u;
                    retire_voice(engine, voice);
                } else {
                    voice->envelope_q16 -= voice->envelope_step_q16;
                }
            }
            if (voice->active != 0u) {
                if (voice->phase_q32 > UINT64_MAX - voice->step_q32)
                    retire_voice(engine, voice);
                else {
                    voice->phase_q32 += voice->step_q32;
                    if ((uint32_t)(voice->phase_q32 >> 32) >=
                        voice->sample.total_frames)
                        retire_voice(engine, voice);
                }
            }
        }
        out[(size_t)f * 2u] = saturate_q15(left);
        out[(size_t)f * 2u + 1u] = saturate_q15(right);
    }
    return 0;
}

uint32_t s760_paged_pcm_active_voices(const s760_paged_pcm_engine_t *engine)
{
    uint32_t i, count = 0u;
    if (engine == NULL) return 0u;
    for (i = 0u; i < S760_PAGED_PCM_MAX_VOICES; ++i)
        if (engine->voices[i].active != 0u) ++count;
    return count;
}
