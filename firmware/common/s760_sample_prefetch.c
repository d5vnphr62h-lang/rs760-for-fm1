#include "s760_sample_prefetch.h"

static int contains_page(const uint32_t *pages, size_t count, uint32_t page)
{
    size_t i;
    for (i = 0u; i < count; ++i)
        if (pages[i] == page) return 1;
    return 0;
}

s760_prefetch_result_t s760_sample_prefetch_plan(
    const s760_sample_desc_t *sample,
    uint32_t cursor_frame,
    uint32_t lookahead_frames,
    uint32_t *page_indices,
    size_t page_capacity,
    size_t *page_count)
{
    uint32_t frame, remaining;
    size_t count = 0u;

    if (page_count != NULL) *page_count = 0u;
    if (!s760_sample_desc_valid(sample) || page_indices == NULL ||
        page_count == NULL || page_capacity == 0u ||
        cursor_frame >= sample->total_frames ||
        lookahead_frames == 0u ||
        lookahead_frames > S760_PREFETCH_MAX_LOOKAHEAD_FRAMES)
        return S760_PREFETCH_ERR_ARGUMENT;

    frame = cursor_frame;
    remaining = lookahead_frames;

    while (remaining != 0u) {
        uint32_t page_index, page_end, segment_end, step;

        if (sample->loop_enabled && frame >= sample->loop_end)
            frame = sample->loop_start;
        if (frame >= sample->total_frames)
            break;

        page_index = frame / S760_SAMPLE_PAGE_MAX_FRAMES;
        if (!contains_page(page_indices, count, page_index)) {
            if (count == page_capacity) {
                *page_count = count;
                return S760_PREFETCH_ERR_CAPACITY;
            }
            page_indices[count++] = page_index;
        }

        page_end = (page_index + 1u) * S760_SAMPLE_PAGE_MAX_FRAMES;
        if (page_end > sample->total_frames)
            page_end = sample->total_frames;
        segment_end = page_end;
        if (sample->loop_enabled && segment_end > sample->loop_end)
            segment_end = sample->loop_end;
        if (segment_end <= frame)
            return S760_PREFETCH_ERR_ARGUMENT;

        step = segment_end - frame;
        if (step > remaining) step = remaining;
        frame += step;
        remaining -= step;
    }

    *page_count = count;
    return S760_PREFETCH_OK;
}
