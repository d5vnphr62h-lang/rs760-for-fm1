#ifndef S760_SAMPLE_PAGE_H
#define S760_SAMPLE_PAGE_H

#include <stdint.h>
#include "s760_pcm.h"

#define S760_SAMPLE_PAGE_HEADER_BYTES 44u
#define S760_SAMPLE_PAGE_MAX_PAYLOAD_BYTES 16372u
#define S760_SAMPLE_PAGE_VERSION 1u
#define S760_SAMPLE_PAGE_CODEC_PCM16_LE 0u
#define S760_SAMPLE_PAGE_FLAG_RATE_ASSUMED 0x0001u
#define S760_SAMPLE_PAGE_FLAG_LOOP_FIELDS_RAW 0x0002u
#define S760_SAMPLE_PAGE_FLAGS_V1 0x0003u

typedef struct {
    uint16_t sample_index;
    uint8_t loop_mode_raw;
    uint16_t flags;
    uint32_t start_point_24_8;
    uint32_t sustain_loop_start_24_8;
    uint32_t sustain_loop_end_24_8;
    uint32_t release_loop_start_24_8;
    uint32_t release_loop_end_24_8;
    uint32_t pcm_bytes;
} s760_sample_page_info_t;

/*
 * Parse an S7PG v1 payload (the bytes after Dinghy's 12-byte slot_store
 * record). The returned PCM pointer aliases payload; the caller must keep
 * that aligned payload buffer alive and immutable while any voice uses it.
 *
 * Loop fields are preserved as raw 24.8 metadata but looping remains disabled
 * until the original S-760 loop-mode semantics are independently specified.
 * Returns 0 on success, -1 on any unsupported or malformed payload.
 */
int s760_sample_page_parse(const uint8_t *payload,
                           uint32_t payload_length,
                           uint16_t expected_sample_index,
                           s760_pcm_sample_t *sample,
                           s760_sample_page_info_t *info);

#endif
