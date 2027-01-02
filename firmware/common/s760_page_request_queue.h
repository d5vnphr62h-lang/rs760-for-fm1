#ifndef S760_PAGE_REQUEST_QUEUE_H
#define S760_PAGE_REQUEST_QUEUE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S760_PAGE_REQUEST_QUEUE_CAPACITY 16u
#define S760_PAGE_REQUEST_QUEUE_MAX_DRAIN 8u

typedef struct {
    uint32_t generation;
    uint32_t sample_id;
    uint32_t page_index;
} s760_page_request_t;

/* Single producer: audio ISR. Single consumer: main loop.
 * Initialize before audio interrupts are enabled. The queue contains metadata
 * only; it never carries payload pointers or performs storage/cache work.
 *
 * One ring entry is reserved to distinguish full from empty, so the usable
 * capacity is CAPACITY - 1. On overflow, push returns 0 and increments the
 * producer-owned overflow counter; existing requests remain intact. */
typedef struct {
    s760_page_request_t entries[S760_PAGE_REQUEST_QUEUE_CAPACITY];
    volatile uint8_t head;
    volatile uint8_t tail;
    volatile uint32_t overflow_count;
} s760_page_request_queue_t;

void s760_page_request_queue_init(s760_page_request_queue_t *queue);

/* Audio-ISR producer API. Returns 1 when queued, 0 when invalid/full. */
int s760_page_request_queue_push_isr(s760_page_request_queue_t *queue,
                                     uint32_t generation,
                                     uint32_t sample_id,
                                     uint32_t page_index);

/* Main-loop consumer API. Returns 1 when an item was read, otherwise 0.
 * max_items is clamped to S760_PAGE_REQUEST_QUEUE_MAX_DRAIN. */
uint32_t s760_page_request_queue_drain(s760_page_request_queue_t *queue,
                                       s760_page_request_t *output,
                                       uint32_t output_capacity,
                                       uint32_t max_items);

int s760_page_request_queue_is_empty(const s760_page_request_queue_t *queue);
uint32_t s760_page_request_queue_overflow_count(
    const s760_page_request_queue_t *queue);

#ifdef __cplusplus
}
#endif
#endif
