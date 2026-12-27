#include "../firmware/common/s760_page_request_queue.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void test_fifo_and_bounded_drain(void)
{
    s760_page_request_queue_t q;
    s760_page_request_t out[8];
    uint32_t n, i;

    s760_page_request_queue_init(&q);
    assert(s760_page_request_queue_is_empty(&q));
    for (i = 0u; i < 6u; ++i)
        assert(s760_page_request_queue_push_isr(&q, 3u, 100u + i, 20u + i));

    n = s760_page_request_queue_drain(&q, out, 8u, 99u);
    assert(n == S760_PAGE_REQUEST_QUEUE_MAX_DRAIN - 2u);
    for (i = 0u; i < n; ++i) {
        assert(out[i].generation == 3u);
        assert(out[i].sample_id == 100u + i);
        assert(out[i].page_index == 20u + i);
    }
    assert(s760_page_request_queue_is_empty(&q));
}

static void test_capacity_and_overflow(void)
{
    s760_page_request_queue_t q;
    s760_page_request_t out[S760_PAGE_REQUEST_QUEUE_CAPACITY];
    uint32_t i, n;

    s760_page_request_queue_init(&q);
    for (i = 0u; i < S760_PAGE_REQUEST_QUEUE_CAPACITY - 1u; ++i)
        assert(s760_page_request_queue_push_isr(&q, 1u, 7u, i));
    assert(!s760_page_request_queue_push_isr(&q, 1u, 7u, 999u));
    assert(s760_page_request_queue_overflow_count(&q) == 1u);

    n = s760_page_request_queue_drain(&q, out,
        S760_PAGE_REQUEST_QUEUE_CAPACITY, S760_PAGE_REQUEST_QUEUE_CAPACITY);
    assert(n == S760_PAGE_REQUEST_QUEUE_MAX_DRAIN);
    for (i = 0u; i < n; ++i) assert(out[i].page_index == i);

    n = s760_page_request_queue_drain(&q, out,
        S760_PAGE_REQUEST_QUEUE_CAPACITY, S760_PAGE_REQUEST_QUEUE_CAPACITY);
    assert(n == (S760_PAGE_REQUEST_QUEUE_CAPACITY - 1u) -
                S760_PAGE_REQUEST_QUEUE_MAX_DRAIN);
    for (i = 0u; i < n; ++i)
        assert(out[i].page_index == i + S760_PAGE_REQUEST_QUEUE_MAX_DRAIN);
    assert(s760_page_request_queue_is_empty(&q));
}

static void test_wrap_and_reuse(void)
{
    s760_page_request_queue_t q;
    s760_page_request_t out[8];
    uint32_t i;

    s760_page_request_queue_init(&q);
    for (i = 0u; i < 12u; ++i)
        assert(s760_page_request_queue_push_isr(&q, 9u, 5u, i));
    assert(s760_page_request_queue_drain(&q, out, 8u, 8u) == 8u);
    for (i = 0u; i < 8u; ++i) assert(out[i].page_index == i);

    for (i = 12u; i < 20u; ++i)
        assert(s760_page_request_queue_push_isr(&q, 9u, 5u, i));
    assert(s760_page_request_queue_drain(&q, out, 8u, 8u) == 8u);
    for (i = 0u; i < 8u; ++i) assert(out[i].page_index == i + 8u);
    assert(s760_page_request_queue_drain(&q, out, 8u, 8u) == 4u);
    for (i = 0u; i < 4u; ++i) assert(out[i].page_index == i + 16u);
    assert(s760_page_request_queue_is_empty(&q));
}

static void test_invalid_and_empty_drain(void)
{
    s760_page_request_queue_t q;
    s760_page_request_t out[2];

    s760_page_request_queue_init(&q);
    assert(!s760_page_request_queue_push_isr(&q, 0u, 1u, 0u));
    assert(!s760_page_request_queue_push_isr(&q, 1u, 0u, 0u));
    assert(s760_page_request_queue_drain(&q, out, 2u, 2u) == 0u);
    assert(s760_page_request_queue_drain(&q, out, 0u, 2u) == 0u);
    assert(s760_page_request_queue_drain(&q, 0, 2u, 2u) == 0u);
    assert(s760_page_request_queue_overflow_count(&q) == 0u);
}

int main(void)
{
    test_fifo_and_bounded_drain();
    test_capacity_and_overflow();
    test_wrap_and_reuse();
    test_invalid_and_empty_drain();
    puts("S-760 page request queue tests: PASS");
    return 0;
}
