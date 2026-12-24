#ifndef S760_SAMPLE_PAGE_H
#define S760_SAMPLE_PAGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bounded PCM16 page contract. This module validates metadata only; it does
 * not perform storage I/O, allocation, cache publication, or ISR locking. */
#define S760_SAMPLE_PAGE_MAX_FRAMES 512u
#define S760_SAMPLE_PAGE_BYTES (S760_SAMPLE_PAGE_MAX_FRAMES * 2u)

typedef struct {
    uint32_t sample_id;
    uint32_t total_frames;
    uint32_t sample_rate_hz;
    uint32_t loop_start;
    uint32_t loop_end;       /* Exclusive. */
    uint8_t root_key;
    int8_t fine_tune_cents;  /* -100..+100. */
    uint8_t loop_enabled;
} s760_sample_desc_t;

typedef struct {
    uint32_t sample_id;
    uint32_t page_index;
    uint32_t first_frame;
    uint32_t byte_offset;
    uint16_t frame_count;
    uint16_t reserved;
    uint32_t byte_length;
    uint32_t crc32;
} s760_sample_page_t;

int s760_sample_desc_valid(const s760_sample_desc_t *sample);
uint32_t s760_sample_page_count(const s760_sample_desc_t *sample);
int s760_sample_page_expected(const s760_sample_desc_t *sample,
                              uint32_t page_index,
                              s760_sample_page_t *page);
int s760_sample_page_valid(const s760_sample_desc_t *sample,
                           const s760_sample_page_t *page,
                           size_t payload_length);
uint32_t s760_sample_crc32(const void *data, size_t length);
int s760_sample_page_crc_valid(const s760_sample_page_t *page,
                               const void *payload,
                               size_t payload_length);

#ifdef __cplusplus
}
#endif
#endif
