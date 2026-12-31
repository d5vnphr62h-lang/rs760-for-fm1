#ifndef S760_PAGED_PCM_H
#define S760_PAGED_PCM_H

#include <stdint.h>
#include "s760_page_request_queue.h"
#include "s760_sample_directory.h"
#include "s760_sample_page_cache.h"
#include "s760_pcm.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef S760_PAGED_PCM_MAX_VOICES
#define S760_PAGED_PCM_MAX_VOICES 4u
#endif

/* Minimum render-call spacing after a main-loop cache-full notification. */
#define S760_PAGED_PCM_REQUEST_RETRY_COOLDOWN_RENDERS 4u

typedef char s760_paged_pcm_voice_capacity_must_be_1_to_4[
    (S760_PAGED_PCM_MAX_VOICES >= 1u && S760_PAGED_PCM_MAX_VOICES <= 4u) ? 1 : -1];

typedef enum {
    S760_PAGED_PCM_PAGE_READY = 0,
    S760_PAGED_PCM_PAGE_LOADING = 1,
    S760_PAGED_PCM_PAGE_MISSING = 2,
    S760_PAGED_PCM_PAGE_STALE = 3,
    S760_PAGED_PCM_PAGE_ERROR = 4,
    S760_PAGED_PCM_PAGE_FAILED = 5
} s760_paged_pcm_page_result_t;

typedef struct {
    uint32_t generation;
    uint32_t sample_id;
    uint32_t first_page_index;
    uint32_t page_count;
    uint32_t total_frames;
    uint32_t sample_rate_hz;
    uint8_t root_key;
    int8_t fine_tune_cents;
} s760_paged_pcm_sample_t;

typedef struct {
    s760_page_cache_handle_t cache_handle;
    uint32_t sample_id;
    uint32_t page_index;
    uint8_t valid;
} s760_paged_pcm_page_handle_t;

typedef struct {
    const s760_sample_directory_t *directory;
    s760_page_cache_t *cache;
    s760_page_request_queue_t *queue;
} s760_paged_pcm_source_t;

typedef struct {
    uint64_t phase_q32;
    uint64_t step_q32;
    s760_paged_pcm_sample_t sample;
    s760_paged_pcm_page_handle_t current_page;
    uint32_t age;
    uint32_t generation;
    uint32_t requested_page_index;
    uint32_t envelope_q16;
    uint32_t envelope_step_q16;
    uint8_t request_valid;
    uint8_t request_latched;
    uint8_t request_attempted;
    uint8_t request_failed;
    uint8_t request_cooldown_renders;
    uint8_t channel;
    uint8_t note;
    uint8_t velocity;
    uint8_t active;
    uint8_t releasing;
    int8_t pan;
} s760_paged_pcm_voice_t;

typedef struct {
    uint32_t page_misses;
    uint32_t queue_full;
    uint32_t stale_pages;
    uint32_t source_errors;
    uint32_t voice_steals;
    uint32_t retired_voices;
} s760_paged_pcm_stats_t;

typedef struct {
    s760_paged_pcm_source_t source;
    s760_paged_pcm_voice_t voices[S760_PAGED_PCM_MAX_VOICES];
    uint32_t output_rate_hz;
    uint32_t age_counter;
    uint32_t release_ms;
    s760_paged_pcm_stats_t stats;
} s760_paged_pcm_engine_t;

#define S760_PAGED_PCM_VOICE_HANDLE_INVALID UINT32_C(0)

/* The directory must already have passed s760_sample_directory_parse() and
 * remain immutable while descriptors or voices reference it. */
int s760_paged_pcm_sample_from_directory(
    const s760_sample_directory_t *directory, uint32_t generation,
    uint32_t sample_id, s760_paged_pcm_sample_t *sample);

void s760_paged_pcm_init(s760_paged_pcm_engine_t *engine,
                         const s760_paged_pcm_source_t *source,
                         uint32_t output_rate_hz, uint32_t release_ms);

int s760_paged_pcm_note_on(s760_paged_pcm_engine_t *engine,
                           const s760_paged_pcm_sample_t *sample,
                           uint8_t note, uint8_t velocity, int8_t pan);

uint32_t s760_paged_pcm_note_on_owned(s760_paged_pcm_engine_t *engine,
                           const s760_paged_pcm_sample_t *sample,
                           uint8_t channel, uint8_t note,
                           uint8_t velocity, int8_t pan);

int s760_paged_pcm_note_off_channel(s760_paged_pcm_engine_t *engine,
                                    uint8_t channel, uint8_t note);
int s760_paged_pcm_note_off_handle(s760_paged_pcm_engine_t *engine,
                                   uint32_t handle);
int s760_paged_pcm_all_notes_off_channel(s760_paged_pcm_engine_t *engine,
                                         uint8_t channel);
void s760_paged_pcm_all_notes_off(s760_paged_pcm_engine_t *engine);

/* Output is interleaved stereo Q15. Page misses produce silence for that
 * output frame while phase and release-envelope time continue to advance.
 * Loop metadata is deliberately ignored: G3 v1 is non-looping. */
int s760_paged_pcm_render(s760_paged_pcm_engine_t *engine,
                          int32_t *interleaved_stereo_q15, uint32_t frames);

uint32_t s760_paged_pcm_active_voices(const s760_paged_pcm_engine_t *engine);

#ifdef __cplusplus
}
#endif
#endif
