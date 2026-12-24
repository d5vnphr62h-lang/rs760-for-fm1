#include "s760_sample_page.h"

#include <limits.h>

int s760_sample_desc_valid(const s760_sample_desc_t *s)
{
    if (s == NULL || s->total_frames == 0u || s->sample_rate_hz == 0u)
        return 0;
    if (s->total_frames > UINT32_MAX / 2u) return 0;
    if (s->fine_tune_cents < -100 || s->fine_tune_cents > 100) return 0;
    if (s->loop_enabled &&
        (s->loop_start >= s->loop_end || s->loop_end > s->total_frames))
        return 0;
    return 1;
}

uint32_t s760_sample_page_count(const s760_sample_desc_t *s)
{
    if (!s760_sample_desc_valid(s)) return 0u;
    return (s->total_frames / S760_SAMPLE_PAGE_MAX_FRAMES) +
           ((s->total_frames % S760_SAMPLE_PAGE_MAX_FRAMES) != 0u);
}

int s760_sample_page_expected(const s760_sample_desc_t *s,
                              uint32_t index,
                              s760_sample_page_t *page)
{
    uint32_t first, remaining, frames;
    if (page == NULL || !s760_sample_desc_valid(s) ||
        index >= s760_sample_page_count(s)) return 0;
    if (index > UINT32_MAX / S760_SAMPLE_PAGE_MAX_FRAMES) return 0;
    first = index * S760_SAMPLE_PAGE_MAX_FRAMES;
    if (first >= s->total_frames || first > UINT32_MAX / 2u) return 0;
    remaining = s->total_frames - first;
    frames = remaining > S760_SAMPLE_PAGE_MAX_FRAMES ?
             S760_SAMPLE_PAGE_MAX_FRAMES : remaining;
    page->sample_id = s->sample_id;
    page->page_index = index;
    page->first_frame = first;
    page->byte_offset = first * 2u;
    page->frame_count = (uint16_t)frames;
    page->reserved = 0u;
    page->byte_length = frames * 2u;
    page->crc32 = 0u; /* supplied by the stored page directory */
    return 1;
}

int s760_sample_page_valid(const s760_sample_desc_t *s,
                           const s760_sample_page_t *page,
                           size_t payload_length)
{
    s760_sample_page_t expected;
    if (page == NULL || !s760_sample_desc_valid(s) ||
        !s760_sample_page_expected(s, page->page_index, &expected))
        return 0;
    if (page->sample_id != expected.sample_id ||
        page->first_frame != expected.first_frame ||
        page->byte_offset != expected.byte_offset ||
        page->frame_count != expected.frame_count ||
        page->byte_length != expected.byte_length ||
        page->reserved != 0u ||
        payload_length != (size_t)expected.byte_length)
        return 0;
    return 1;
}

/* IEEE CRC-32, reflected polynomial 0xEDB88320. */
uint32_t s760_sample_crc32(const void *data, size_t length)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = UINT32_C(0xFFFFFFFF);
    size_t i;
    unsigned bit;
    if (data == NULL && length != 0u) return 0u;
    for (i = 0u; i < length; ++i) {
        crc ^= p[i];
        for (bit = 0u; bit < 8u; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xEDB88320) : 0u);
    }
    return crc ^ UINT32_C(0xFFFFFFFF);
}

int s760_sample_page_crc_valid(const s760_sample_page_t *page,
                               const void *payload,
                               size_t payload_length)
{
    if (page == NULL || payload == NULL ||
        payload_length != (size_t)page->byte_length)
        return 0;
    return s760_sample_crc32(payload, payload_length) == page->crc32;
}
