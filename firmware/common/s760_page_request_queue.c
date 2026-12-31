#include "s760_page_request_queue.h"

#define REQUEST_QUEUE_MASK (S760_PAGE_REQUEST_QUEUE_CAPACITY - 1u)

typedef char failure_queue_capacity_must_be_power_of_two[
    ((S760_PAGE_FAILURE_QUEUE_CAPACITY >= 2u) &&
     ((S760_PAGE_FAILURE_QUEUE_CAPACITY & (S760_PAGE_FAILURE_QUEUE_CAPACITY - 1u)) == 0u)) ? 1 : -1];

typedef char request_queue_capacity_must_be_power_of_two[
    ((S760_PAGE_REQUEST_QUEUE_CAPACITY >= 2u) &&
     ((S760_PAGE_REQUEST_QUEUE_CAPACITY & (S760_PAGE_REQUEST_QUEUE_CAPACITY - 1u)) == 0u)) ? 1 : -1];

#if defined(__GNUC__) || defined(__clang__)
#define REQUEST_QUEUE_BARRIER() __asm__ volatile ("" ::: "memory")
#else
#define REQUEST_QUEUE_BARRIER() do { } while (0)
#endif

#ifdef S760_PAGE_REQUEST_QUEUE_TEST_HOOK
extern void s760_page_request_queue_test_hook(unsigned point,
    s760_page_request_queue_t *queue, uint8_t tail, uint8_t head);
#define REQUEST_QUEUE_TEST_HOOK(point, queue, tail, head) \
    s760_page_request_queue_test_hook((point), (queue), (tail), (head))
#else
#define REQUEST_QUEUE_TEST_HOOK(point, queue, tail, head) do { \
    (void)(point); (void)(queue); (void)(tail); (void)(head); \
} while (0)
#endif

void s760_page_request_queue_init(s760_page_request_queue_t *q)
{
    uint32_t i;
    if (q == 0) return;
    q->head = 0u; q->tail = 0u; q->overflow_count = 0u;
    q->failure_head = 0u; q->failure_tail = 0u; q->failure_overflow = 0u;
    for (i = 0u; i < S760_PAGE_REQUEST_QUEUE_CAPACITY; ++i) {
        q->entries[i].generation = 0u;
        q->entries[i].sample_id = 0u;
        q->entries[i].page_index = 0u;
        q->failures[i % S760_PAGE_FAILURE_QUEUE_CAPACITY].generation = 0u;
        q->failures[i % S760_PAGE_FAILURE_QUEUE_CAPACITY].sample_id = 0u;
        q->failures[i % S760_PAGE_FAILURE_QUEUE_CAPACITY].page_index = 0u;
    }
}

int s760_page_request_queue_push_isr(s760_page_request_queue_t *q,
    uint32_t generation, uint32_t sample_id, uint32_t page_index)
{
    uint8_t head, next;
    s760_page_request_t *entry;
    if (q == 0 || generation == 0u || sample_id == 0u) return 0;
    head = q->head;
    next = (uint8_t)((head + 1u) & REQUEST_QUEUE_MASK);
    if (next == q->tail) { ++q->overflow_count; return 0; }
    entry = &q->entries[head];
    entry->generation = generation;
    entry->sample_id = sample_id;
    entry->page_index = page_index;
    REQUEST_QUEUE_BARRIER();
    q->head = next;
    return 1;
}

uint32_t s760_page_request_queue_drain(s760_page_request_queue_t *q,
    s760_page_request_t *output, uint32_t output_capacity, uint32_t max_items)
{
    uint32_t copied = 0u;
    if (q == 0 || output == 0 || output_capacity == 0u) return 0u;
    if (max_items > S760_PAGE_REQUEST_QUEUE_MAX_DRAIN)
        max_items = S760_PAGE_REQUEST_QUEUE_MAX_DRAIN;
    if (max_items > output_capacity) max_items = output_capacity;
    while (copied < max_items) {
        uint8_t tail = q->tail;
        uint8_t head;
        REQUEST_QUEUE_TEST_HOOK(1u, q, tail, q->head);
        head = q->head;
        if (tail == head) break;
        REQUEST_QUEUE_TEST_HOOK(2u, q, tail, head);
        REQUEST_QUEUE_BARRIER();
        output[copied] = q->entries[tail];
        REQUEST_QUEUE_TEST_HOOK(3u, q, tail, head);
        q->tail = (uint8_t)((tail + 1u) & REQUEST_QUEUE_MASK);
        ++copied;
    }
    return copied;
}

int s760_page_request_queue_is_empty(const s760_page_request_queue_t *q)
{ return q == 0 || q->head == q->tail; }

uint32_t s760_page_request_queue_overflow_count(const s760_page_request_queue_t *q)
{ return q == 0 ? 0u : q->overflow_count; }

#define FAILURE_QUEUE_MASK (S760_PAGE_FAILURE_QUEUE_CAPACITY - 1u)

int s760_page_failure_publish_main(s760_page_request_queue_t *q,
    uint32_t generation, uint32_t sample_id, uint32_t page_index)
{
    uint8_t head, next;
    s760_page_request_t *entry;
    if (q == 0 || generation == 0u || sample_id == 0u) return 0;
    head = q->failure_head;
    next = (uint8_t)((head + 1u) & FAILURE_QUEUE_MASK);
    if (next == q->failure_tail) {
        q->failure_overflow = 1u;
        return 0;
    }
    entry = &q->failures[head];
    entry->generation = generation;
    entry->sample_id = sample_id;
    entry->page_index = page_index;
    REQUEST_QUEUE_BARRIER();
    q->failure_head = next;
    return 1;
}

int s760_page_failure_pop_isr(s760_page_request_queue_t *q,
    s760_page_request_t *failure)
{
    uint8_t tail, head;
    if (q == 0 || failure == 0) return 0;
    tail = q->failure_tail;
    head = q->failure_head;
    if (tail == head) return 0;
    REQUEST_QUEUE_BARRIER();
    *failure = q->failures[tail];
    q->failure_tail = (uint8_t)((tail + 1u) & FAILURE_QUEUE_MASK);
    return 1;
}

int s760_page_failure_take_overflow_isr(s760_page_request_queue_t *q)
{
    uint8_t overflow;
    if (q == 0) return 0;
    overflow = q->failure_overflow;
    q->failure_overflow = 0u;
    return overflow != 0u;
}
