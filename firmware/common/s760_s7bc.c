#include "s760_s7bc.h"

#include <limits.h>

static uint16_t s7bc_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t s7bc_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

s760_s7bc_result_t s760_s7bc_validate(
    const void *bytes, size_t length,
    s760_sample_directory_t *directory_scratch,
    s760_s7bc_view_t *view)
{
    const uint8_t *p = (const uint8_t *)bytes;
    const uint8_t *directory_bytes;
    const uint8_t *payload;
    uint32_t dir_len, payload_len, dir_crc, payload_crc;
    size_t payload_start, expected_length;
    uint32_t i;

    if (bytes == NULL || directory_scratch == NULL || view == NULL)
        return S760_S7BC_ERR_ARGUMENT;
    if (length < S760_S7BC_HEADER_BYTES ||
        p[0] != (uint8_t)'S' || p[1] != (uint8_t)'7' ||
        p[2] != (uint8_t)'B' || p[3] != (uint8_t)'C' ||
        s7bc_u16(p + 6u) != S760_S7BC_HEADER_BYTES ||
        s7bc_u32(p + 24u) != 0u || s7bc_u32(p + 28u) != 0u)
        return S760_S7BC_ERR_HEADER;
    if (s7bc_u16(p + 4u) != S760_S7BC_VERSION)
        return S760_S7BC_ERR_VERSION;

    dir_len = s7bc_u32(p + 8u);
    payload_len = s7bc_u32(p + 12u);
    dir_crc = s7bc_u32(p + 16u);
    payload_crc = s7bc_u32(p + 20u);
    if (dir_len < S760_SAMPLE_DIRECTORY_HEADER_BYTES ||
        dir_len > S760_S7BC_MAX_DIRECTORY_BYTES ||
        payload_len == 0u || payload_len > S760_S7BC_MAX_PAYLOAD_BYTES)
        return S760_S7BC_ERR_LIMIT;
    /* On 32-bit hosts, guard the addition explicitly. On wider hosts a
     * uint32_t directory length cannot overflow size_t here. */
#if SIZE_MAX <= UINT32_MAX
    if (dir_len > (uint32_t)(SIZE_MAX - S760_S7BC_HEADER_BYTES))
        return S760_S7BC_ERR_LENGTH;
#endif
    payload_start = S760_S7BC_HEADER_BYTES + (size_t)dir_len;
    if ((size_t)payload_len > SIZE_MAX - payload_start)
        return S760_S7BC_ERR_LENGTH;
    expected_length = payload_start + (size_t)payload_len;
    if (length != expected_length)
        return S760_S7BC_ERR_LENGTH;

    directory_bytes = p + S760_S7BC_HEADER_BYTES;
    payload = p + payload_start;
    if (s760_sample_directory_crc32(directory_bytes, dir_len) != dir_crc)
        return S760_S7BC_ERR_DIRECTORY_CRC;
    if (s760_sample_directory_parse(directory_bytes, dir_len,
                                    directory_scratch) != S760_SAMPLE_DIRECTORY_OK)
        return S760_S7BC_ERR_DIRECTORY;
    if (s760_sample_directory_crc32(payload, payload_len) != payload_crc)
        return S760_S7BC_ERR_PAYLOAD_CRC;

    for (i = 0u; i < directory_scratch->page_count; ++i) {
        const s760_sample_directory_page_t *page =
            &directory_scratch->pages[i];
        if (page->storage_offset > payload_len ||
            page->payload_bytes > payload_len - page->storage_offset)
            return S760_S7BC_ERR_EXTENT;
        if (s760_sample_directory_crc32(payload + page->storage_offset,
                                        page->payload_bytes) != page->payload_crc32)
            return S760_S7BC_ERR_PAGE_CRC;
    }

    view->directory = directory_scratch;
    view->payload = payload;
    view->payload_bytes = payload_len;
    return S760_S7BC_OK;
}
