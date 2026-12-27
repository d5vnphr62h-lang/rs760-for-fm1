#ifndef S760_S7BC_H
#define S760_S7BC_H

#include <stddef.h>
#include <stdint.h>
#include "s760_sample_directory.h"

#ifdef __cplusplus
extern "C" {
#endif

#define S760_S7BC_HEADER_BYTES 32u
#define S760_S7BC_VERSION 1u
#define S760_S7BC_MAX_DIRECTORY_BYTES (S760_SAMPLE_DIRECTORY_HEADER_BYTES + S760_SAMPLE_DIRECTORY_MAX_SAMPLES * S760_SAMPLE_DIRECTORY_SAMPLE_ENTRY_BYTES + S760_SAMPLE_DIRECTORY_MAX_PAGES * S760_SAMPLE_DIRECTORY_PAGE_ENTRY_BYTES)
#define S760_S7BC_MAX_PAYLOAD_BYTES (S760_SAMPLE_DIRECTORY_MAX_PAGES * 1024u)

typedef enum {
    S760_S7BC_OK = 0,
    S760_S7BC_ERR_ARGUMENT = -1,
    S760_S7BC_ERR_HEADER = -2,
    S760_S7BC_ERR_VERSION = -3,
    S760_S7BC_ERR_LENGTH = -4,
    S760_S7BC_ERR_LIMIT = -5,
    S760_S7BC_ERR_DIRECTORY_CRC = -6,
    S760_S7BC_ERR_DIRECTORY = -7,
    S760_S7BC_ERR_PAYLOAD_CRC = -8,
    S760_S7BC_ERR_EXTENT = -9,
    S760_S7BC_ERR_PAGE_CRC = -10
} s760_s7bc_result_t;

typedef struct {
    const s760_sample_directory_t *directory;
    const uint8_t *payload;
    uint32_t payload_bytes;
} s760_s7bc_view_t;

/* Validates a complete in-memory S7BC v1 container.
 * directory_scratch is caller-owned and may be modified on failure.
 * view is not modified unless every container, directory, extent and page
 * checksum passes. Payload bytes remain owned by the caller. */
s760_s7bc_result_t s760_s7bc_validate(
    const void *bytes, size_t length,
    s760_sample_directory_t *directory_scratch,
    s760_s7bc_view_t *view);

#ifdef __cplusplus
}
#endif
#endif
