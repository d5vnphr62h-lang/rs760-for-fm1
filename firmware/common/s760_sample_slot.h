#ifndef S760_SAMPLE_SLOT_H
#define S760_SAMPLE_SLOT_H

#include "s760_pcm.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S760_SAMPLE_SLOT_HEADER_BYTES 44u
#define S760_SAMPLE_SLOT_VERSION 1u
#define S760_SAMPLE_SLOT_CODEC_PCM16_LE 0u
#define S760_SAMPLE_SLOT_FLAG_RATE_ASSUMED 0x0001u
#define S760_SAMPLE_SLOT_FLAG_LOOP_FIELDS_RAW 0x0002u
#define S760_SAMPLE_SLOT_FLAGS_SUPPORTED 0x0003u
#define S760_SAMPLE_SLOT_OUTER_HEADER_BYTES 12u

typedef enum {
    S760_SAMPLE_SLOT_OK = 0,
    S760_SAMPLE_SLOT_ERR_ARGUMENT = -1,
    S760_SAMPLE_SLOT_ERR_ALIGNMENT = -2,
    S760_SAMPLE_SLOT_ERR_HEADER = -3,
    S760_SAMPLE_SLOT_ERR_VERSION = -4,
    S760_SAMPLE_SLOT_ERR_CODEC = -5,
    S760_SAMPLE_SLOT_ERR_FLAGS = -6,
    S760_SAMPLE_SLOT_ERR_METADATA = -7,
    S760_SAMPLE_SLOT_ERR_LENGTH = -8
} s760_sample_slot_result_t;

/* Parsed view. The PCM pointer borrows the caller's payload buffer. That
 * buffer must remain immutable and resident for every queued command and
 * active/releasing voice that references pcm_sample. Raw loop fields are
 * retained for inspection but are deliberately not enabled for playback. */
typedef struct {
    uint16_t sample_index;
    uint8_t raw_loop_mode;
    uint16_t flags;
    uint32_t raw_start_point_24_8;
    uint32_t raw_sustain_start_24_8;
    uint32_t raw_sustain_end_24_8;
    uint32_t raw_release_start_24_8;
    uint32_t raw_release_end_24_8;
    s760_pcm_sample_t pcm_sample;
} s760_sample_slot_view_t;

/* Validate the Dinghy 12-byte outer slot header and return its exact payload
 * length. expected_magic is SLOT_MAGIC XOR STORE_MAGIC. */
int s760_sample_slot_outer_length(const void *header, size_t header_length,
                                  uint32_t expected_magic, uint32_t capacity,
                                  uint32_t *payload_length);

/* Parse the inner S7PG v1 payload. The caller must first verify the outer
 * Dinghy slot_load() record CRC. No allocation, copying, storage access or
 * publication occurs here. */
s760_sample_slot_result_t s760_sample_slot_parse(
    const void *payload,
    size_t payload_length,
    s760_sample_slot_view_t *view);

#ifdef __cplusplus
}
#endif
#endif
