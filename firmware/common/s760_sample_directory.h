#ifndef S760_SAMPLE_DIRECTORY_H
#define S760_SAMPLE_DIRECTORY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S760_SAMPLE_DIRECTORY_HEADER_BYTES 24u
#define S760_SAMPLE_DIRECTORY_SAMPLE_ENTRY_BYTES 32u
#define S760_SAMPLE_DIRECTORY_PAGE_ENTRY_BYTES 28u
#define S760_SAMPLE_DIRECTORY_MAX_SAMPLES 64u
#define S760_SAMPLE_DIRECTORY_MAX_PAGES 512u
#define S760_SAMPLE_DIRECTORY_VERSION 1u
#define S760_SAMPLE_DIRECTORY_FLAG_LOOP 0x0001u

typedef enum {
    S760_SAMPLE_DIRECTORY_OK = 0,
    S760_SAMPLE_DIRECTORY_ERR_ARGUMENT = -1,
    S760_SAMPLE_DIRECTORY_ERR_HEADER = -2,
    S760_SAMPLE_DIRECTORY_ERR_VERSION = -3,
    S760_SAMPLE_DIRECTORY_ERR_LENGTH = -4,
    S760_SAMPLE_DIRECTORY_ERR_LIMIT = -5,
    S760_SAMPLE_DIRECTORY_ERR_CRC = -6,
    S760_SAMPLE_DIRECTORY_ERR_SAMPLE = -7,
    S760_SAMPLE_DIRECTORY_ERR_PAGE = -8,
    S760_SAMPLE_DIRECTORY_ERR_STORAGE = -9
} s760_sample_directory_result_t;

typedef struct {
    uint32_t sample_id;
    uint32_t first_page_index;
    uint32_t sample_page_count;
    uint32_t total_frames;
    uint32_t sample_rate_hz;
    uint32_t loop_start;
    uint32_t loop_end;
    uint8_t root_key;
    int8_t fine_tune_cents;
    uint16_t flags;
} s760_sample_directory_sample_t;

typedef struct {
    uint32_t sample_id;
    uint32_t page_index;
    uint32_t first_frame;
    uint32_t storage_offset;
    uint16_t frame_count;
    uint16_t reserved;
    uint32_t payload_bytes;
    uint32_t payload_crc32;
} s760_sample_directory_page_t;

typedef struct {
    uint16_t sample_count;
    uint32_t page_count;
    s760_sample_directory_sample_t samples[S760_SAMPLE_DIRECTORY_MAX_SAMPLES];
    s760_sample_directory_page_t pages[S760_SAMPLE_DIRECTORY_MAX_PAGES];
} s760_sample_directory_t;

/* Parse a complete S7DR v1 directory. Output remains byte-for-byte unchanged
 * on failure. The parser performs no allocation or I/O. */
s760_sample_directory_result_t s760_sample_directory_parse(
    const void *bytes, size_t length, s760_sample_directory_t *output);
uint32_t s760_sample_directory_crc32(const void *bytes, size_t length);

#ifdef __cplusplus
}
#endif
#endif
