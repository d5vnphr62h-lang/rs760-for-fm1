#ifndef S760_SAMPLE_PREFETCH_H
#define S760_SAMPLE_PREFETCH_H

#include "s760_sample_page.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S760_PREFETCH_MAX_LOOKAHEAD_FRAMES 4096u

typedef enum {
    S760_PREFETCH_OK = 1,
    S760_PREFETCH_ERR_ARGUMENT = 0,
    S760_PREFETCH_ERR_CAPACITY = -1
} s760_prefetch_result_t;

/* Build an ordered, duplicate-free list of page indices touched by the
 * [cursor_frame, cursor_frame + lookahead_frames) playback horizon.
 *
 * Looping follows the PCM engine's end-exclusive loop rule: when the cursor
 * reaches loop_end it wraps to loop_start. A non-looping sample stops at
 * total_frames. The planner performs no I/O, allocation, or cache mutation.
 *
 * lookahead_frames is deliberately bounded to 4096 so work is deterministic.
 * On capacity failure, page_count reports the number of pages already
 * discovered; the caller must retry with a larger output array. */
s760_prefetch_result_t s760_sample_prefetch_plan(
    const s760_sample_desc_t *sample,
    uint32_t cursor_frame,
    uint32_t lookahead_frames,
    uint32_t *page_indices,
    size_t page_capacity,
    size_t *page_count);

#ifdef __cplusplus
}
#endif
#endif
