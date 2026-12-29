#include "../firmware/common/s760_page_request_queue.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static unsigned armed_point;
static int hook_fired;
static int hook_push_result;

void s760_page_request_queue_test_hook(unsigned point,
    s760_page_request_queue_t *queue, uint8_t tail, uint8_t head)
{
    if (!hook_fired && point == armed_point) {
        hook_fired = 1;
        hook_push_result = s760_page_request_queue_push_isr(
            queue, 7u, 700u + point, 900u + point);
    }
    (void)tail;
    (void)head;
}

static void arm(unsigned point)
{
    armed_point = point;
    hook_fired = 0;
    hook_push_result = -1;
}

static void test_push_after_tail_snapshot_is_visible(void)
{
    s760_page_request_queue_t q;
    s760_page_request_t out[2];
    s760_page_request_queue_init(&q);
    arm(1u);
    assert(s760_page_request_queue_drain(&q, out, 2u, 1u) == 1u);
    assert(hook_fired && hook_push_result == 1);
    assert(out[0].sample_id == 701u && out[0].page_index == 901u);
    assert(s760_page_request_queue_is_empty(&q));
}

static void test_push_after_head_snapshot_is_deferred(void)
{
    s760_page_request_queue_t q;
    s760_page_request_t out[2];
    s760_page_request_queue_init(&q);
    assert(s760_page_request_queue_push_isr(&q, 2u, 20u, 200u));
    arm(2u);
    assert(s760_page_request_queue_drain(&q, out, 2u, 1u) == 1u);
    assert(hook_fired && hook_push_result == 1);
    assert(out[0].sample_id == 20u && out[0].page_index == 200u);
    arm(99u);
    assert(s760_page_request_queue_drain(&q, out, 2u, 2u) == 1u);
    assert(out[0].sample_id == 702u && out[0].page_index == 902u);
    assert(s760_page_request_queue_is_empty(&q));
}

static void test_push_before_tail_publish_is_safely_rejected(void)
{
    s760_page_request_queue_t q;
    s760_page_request_t out[S760_PAGE_REQUEST_QUEUE_CAPACITY];
    uint32_t i, n;
    s760_page_request_queue_init(&q);
    for (i = 0u; i < S760_PAGE_REQUEST_QUEUE_CAPACITY - 1u; ++i)
        assert(s760_page_request_queue_push_isr(&q, 3u, 30u + i, i));
    arm(3u);
    assert(s760_page_request_queue_drain(&q, out,
        S760_PAGE_REQUEST_QUEUE_CAPACITY, 1u) == 1u);
    assert(hook_fired && hook_push_result == 0);
    assert(s760_page_request_queue_overflow_count(&q) == 1u);
    assert(out[0].page_index == 0u);
    assert(s760_page_request_queue_push_isr(&q, 3u, 99u, 99u));
    n = s760_page_request_queue_drain(&q, out,
        S760_PAGE_REQUEST_QUEUE_CAPACITY, S760_PAGE_REQUEST_QUEUE_CAPACITY);
    assert(n == S760_PAGE_REQUEST_QUEUE_MAX_DRAIN);
    for (i = 0u; i < n; ++i)
        assert(out[i].page_index == i + 1u);
    n = s760_page_request_queue_drain(&q, out,
        S760_PAGE_REQUEST_QUEUE_CAPACITY, S760_PAGE_REQUEST_QUEUE_CAPACITY);
    assert(n == 7u);
    for (i = 0u; i < n; ++i)
        if (i < 6u) assert(out[i].page_index == i + 9u);
        else assert(out[i].page_index == 99u);
    assert(s760_page_request_queue_is_empty(&q));
}

int main(void)
{
    test_push_after_tail_snapshot_is_visible();
    test_push_after_head_snapshot_is_deferred();
    test_push_before_tail_publish_is_safely_rejected();
    puts("S-760 queue deterministic preemption tests: PASS");
    return 0;
}
