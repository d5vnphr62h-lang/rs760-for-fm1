#include "s760_sample_directory.h"

#include <limits.h>

static uint16_t read_u16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int8_t read_i8(const uint8_t *p)
{
    int value = (int)p[0];
    if (value >= 128) value -= 256;
    return (int8_t)value;
}

static void decode_sample(const uint8_t *e, s760_sample_directory_sample_t *s)
{
    s->sample_id = read_u32(e);
    s->first_page_index = read_u32(e + 4u);
    s->sample_page_count = read_u32(e + 8u);
    s->total_frames = read_u32(e + 12u);
    s->sample_rate_hz = read_u32(e + 16u);
    s->loop_start = read_u32(e + 20u);
    s->loop_end = read_u32(e + 24u);
    s->root_key = e[28];
    s->fine_tune_cents = read_i8(e + 29u);
    s->flags = read_u16(e + 30u);
}

static void decode_page(const uint8_t *e, s760_sample_directory_page_t *pg)
{
    pg->sample_id = read_u32(e);
    pg->page_index = read_u32(e + 4u);
    pg->first_frame = read_u32(e + 8u);
    pg->storage_offset = read_u32(e + 12u);
    pg->frame_count = read_u16(e + 16u);
    pg->reserved = read_u16(e + 18u);
    pg->payload_bytes = read_u32(e + 20u);
    pg->payload_crc32 = read_u32(e + 24u);
}

static const uint8_t *sample_entry(const uint8_t *p, uint32_t i)
{
    return p + S760_SAMPLE_DIRECTORY_HEADER_BYTES +
           i * S760_SAMPLE_DIRECTORY_SAMPLE_ENTRY_BYTES;
}

static const uint8_t *page_entry(const uint8_t *p, uint16_t sample_count, uint32_t i)
{
    return p + S760_SAMPLE_DIRECTORY_HEADER_BYTES +
           (uint32_t)sample_count * S760_SAMPLE_DIRECTORY_SAMPLE_ENTRY_BYTES +
           i * S760_SAMPLE_DIRECTORY_PAGE_ENTRY_BYTES;
}

uint32_t s760_sample_directory_crc32(const void *bytes, size_t length)
{
    const uint8_t *p = (const uint8_t *)bytes;
    uint32_t crc = UINT32_C(0xFFFFFFFF);
    size_t i;
    unsigned bit;
    if (bytes == NULL && length != 0u) return 0u;
    for (i = 0u; i < length; ++i) {
        crc ^= p[i];
        for (bit = 0u; bit < 8u; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xEDB88320) : 0u);
    }
    return crc ^ UINT32_C(0xFFFFFFFF);
}

static int storage_ranges_overlap(const s760_sample_directory_page_t *a,
                                  const s760_sample_directory_page_t *b)
{
    /* Callers validate both end additions before reaching this function. */
    uint32_t a_end = a->storage_offset + a->payload_bytes;
    uint32_t b_end = b->storage_offset + b->payload_bytes;
    return a->storage_offset < b_end && b->storage_offset < a_end;
}

s760_sample_directory_result_t s760_sample_directory_parse(
    const void *bytes, size_t length, s760_sample_directory_t *output)
{
    const uint8_t *p = (const uint8_t *)bytes;
    uint16_t sample_count, sample_entry_bytes;
    uint32_t page_count, directory_bytes, expected_bytes, expected_first_page = 0u;
    uint32_t i, j, k;

    if (bytes == NULL || output == NULL)
        return S760_SAMPLE_DIRECTORY_ERR_ARGUMENT;
    if (length < S760_SAMPLE_DIRECTORY_HEADER_BYTES ||
        p[0] != (uint8_t)'S' || p[1] != (uint8_t)'7' ||
        p[2] != (uint8_t)'D' || p[3] != (uint8_t)'R')
        return S760_SAMPLE_DIRECTORY_ERR_HEADER;
    if (read_u16(p + 4u) != S760_SAMPLE_DIRECTORY_VERSION)
        return S760_SAMPLE_DIRECTORY_ERR_VERSION;
    if (read_u16(p + 6u) != S760_SAMPLE_DIRECTORY_HEADER_BYTES)
        return S760_SAMPLE_DIRECTORY_ERR_HEADER;

    sample_count = read_u16(p + 8u);
    sample_entry_bytes = read_u16(p + 10u);
    page_count = read_u32(p + 12u);
    directory_bytes = read_u32(p + 16u);
    if (sample_entry_bytes != S760_SAMPLE_DIRECTORY_SAMPLE_ENTRY_BYTES)
        return S760_SAMPLE_DIRECTORY_ERR_HEADER;
    if (sample_count == 0u || page_count == 0u)
        return S760_SAMPLE_DIRECTORY_ERR_LENGTH;
    if (sample_count > S760_SAMPLE_DIRECTORY_MAX_SAMPLES ||
        page_count > S760_SAMPLE_DIRECTORY_MAX_PAGES)
        return S760_SAMPLE_DIRECTORY_ERR_LIMIT;

    /* Limits above make these products and their sum fit in uint32_t. */
    expected_bytes = S760_SAMPLE_DIRECTORY_HEADER_BYTES +
        (uint32_t)sample_count * S760_SAMPLE_DIRECTORY_SAMPLE_ENTRY_BYTES +
        page_count * S760_SAMPLE_DIRECTORY_PAGE_ENTRY_BYTES;
    if (directory_bytes != expected_bytes || length != (size_t)directory_bytes)
        return S760_SAMPLE_DIRECTORY_ERR_LENGTH;
    if (s760_sample_directory_crc32(p + S760_SAMPLE_DIRECTORY_HEADER_BYTES,
            length - S760_SAMPLE_DIRECTORY_HEADER_BYTES) != read_u32(p + 20u))
        return S760_SAMPLE_DIRECTORY_ERR_CRC;

    /* Pass 1: sample metadata and a contiguous partition of the page table. */
    for (i = 0u; i < sample_count; ++i) {
        s760_sample_directory_sample_t s;
        decode_sample(sample_entry(p, i), &s);
        if (s.sample_id == 0u || s.total_frames == 0u ||
            s.sample_rate_hz == 0u || s.sample_rate_hz > 192000u ||
            s.root_key > 127u || s.fine_tune_cents < -100 ||
            s.fine_tune_cents > 100 ||
            (s.flags & (uint16_t)~S760_SAMPLE_DIRECTORY_FLAG_LOOP) != 0u ||
            s.sample_page_count == 0u)
            return S760_SAMPLE_DIRECTORY_ERR_SAMPLE;
        if (i != 0u) {
            s760_sample_directory_sample_t previous;
            decode_sample(sample_entry(p, i - 1u), &previous);
            if (previous.sample_id >= s.sample_id)
                return S760_SAMPLE_DIRECTORY_ERR_SAMPLE;
        }
        if (expected_first_page > page_count ||
            s.first_page_index != expected_first_page ||
            s.sample_page_count > page_count - expected_first_page)
            return S760_SAMPLE_DIRECTORY_ERR_SAMPLE;
        if ((s.flags & S760_SAMPLE_DIRECTORY_FLAG_LOOP) != 0u) {
            if (s.loop_start >= s.loop_end || s.loop_end > s.total_frames)
                return S760_SAMPLE_DIRECTORY_ERR_SAMPLE;
        } else if (s.loop_start != 0u || s.loop_end != 0u) {
            return S760_SAMPLE_DIRECTORY_ERR_SAMPLE;
        }
        expected_first_page += s.sample_page_count;
    }
    if (expected_first_page != page_count)
        return S760_SAMPLE_DIRECTORY_ERR_SAMPLE;

    /* Pass 2: validate each page's local fields and storage arithmetic. */
    for (i = 0u; i < page_count; ++i) {
        s760_sample_directory_page_t pg;
        decode_page(page_entry(p, sample_count, i), &pg);
        if (pg.frame_count == 0u || pg.frame_count > 512u ||
            pg.reserved != 0u || pg.payload_bytes != (uint32_t)pg.frame_count * 2u ||
            pg.storage_offset > UINT32_MAX - pg.payload_bytes)
            return S760_SAMPLE_DIRECTORY_ERR_PAGE;
    }

    /* Pass 3: ownership, sequential indices, complete coverage and no overlap. */
    for (i = 0u; i < sample_count; ++i) {
        s760_sample_directory_sample_t s;
        uint32_t next_frame = 0u;
        decode_sample(sample_entry(p, i), &s);
        for (j = 0u; j < s.sample_page_count; ++j) {
            s760_sample_directory_page_t pg;
            decode_page(page_entry(p, sample_count, s.first_page_index + j), &pg);
            if (next_frame > s.total_frames ||
                pg.sample_id != s.sample_id || pg.page_index != j ||
                pg.first_frame != next_frame ||
                pg.frame_count > s.total_frames - next_frame)
                return S760_SAMPLE_DIRECTORY_ERR_PAGE;
            next_frame += pg.frame_count;
            for (k = 0u; k < s.first_page_index + j; ++k) {
                s760_sample_directory_page_t previous;
                decode_page(page_entry(p, sample_count, k), &previous);
                if (storage_ranges_overlap(&pg, &previous))
                    return S760_SAMPLE_DIRECTORY_ERR_STORAGE;
            }
        }
        if (next_frame != s.total_frames)
            return S760_SAMPLE_DIRECTORY_ERR_PAGE;
    }

    /* Pass 4: publish only after all validation succeeds. */
    output->sample_count = sample_count;
    output->page_count = page_count;
    for (i = 0u; i < sample_count; ++i)
        decode_sample(sample_entry(p, i), &output->samples[i]);
    for (i = 0u; i < page_count; ++i)
        decode_page(page_entry(p, sample_count, i), &output->pages[i]);
    return S760_SAMPLE_DIRECTORY_OK;
}
