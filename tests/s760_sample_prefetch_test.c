#include "../firmware/common/s760_sample_prefetch.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static s760_sample_desc_t sample_desc(uint32_t frames)
{
    s760_sample_desc_t s;
    s.sample_id = 1u;
    s.total_frames = frames;
    s.sample_rate_hz = 44100u;
    s.loop_start = 0u;
    s.loop_end = 0u;
    s.root_key = 60u;
    s.fine_tune_cents = 0;
    s.loop_enabled = 0u;
    return s;
}

static void test_non_loop_page_boundaries(void)
{
    s760_sample_desc_t s = sample_desc(2048u);
    uint32_t pages[4] = {99u, 99u, 99u, 99u};
    size_t count = 0u;
    assert(s760_sample_prefetch_plan(&s, 500u, 600u, pages, 4u, &count) ==
           S760_PREFETCH_OK);
    assert(count == 3u);
    assert(pages[0] == 0u && pages[1] == 1u && pages[2] == 2u);
}

static void test_loop_wrap_and_order(void)
{
    s760_sample_desc_t s = sample_desc(2048u);
    uint32_t pages[4];
    size_t count = 0u;
    s.loop_enabled = 1u;
    s.loop_start = 300u;
    s.loop_end = 700u;
    assert(s760_sample_prefetch_plan(&s, 650u, 200u, pages, 4u, &count) ==
           S760_PREFETCH_OK);
    assert(count == 2u);
    assert(pages[0] == 1u && pages[1] == 0u);
}

static void test_cursor_after_loop_end_wraps(void)
{
    s760_sample_desc_t s = sample_desc(2048u);
    uint32_t pages[4];
    size_t count = 0u;
    s.loop_enabled = 1u;
    s.loop_start = 300u;
    s.loop_end = 700u;
    assert(s760_sample_prefetch_plan(&s, 900u, 100u, pages, 4u, &count) ==
           S760_PREFETCH_OK);
    assert(count == 1u && pages[0] == 0u);
}

static void test_short_loop_deduplicates_page(void)
{
    s760_sample_desc_t s = sample_desc(1024u);
    uint32_t pages[2];
    size_t count = 0u;
    s.loop_enabled = 1u;
    s.loop_start = 100u;
    s.loop_end = 200u;
    assert(s760_sample_prefetch_plan(&s, 150u, 1000u, pages, 2u, &count) ==
           S760_PREFETCH_OK);
    assert(count == 1u && pages[0] == 0u);
}

static void test_capacity_and_arguments(void)
{
    s760_sample_desc_t s = sample_desc(2048u);
    uint32_t pages[1];
    size_t count = 0u;
    assert(s760_sample_prefetch_plan(&s, 0u, 1536u, pages, 1u, &count) ==
           S760_PREFETCH_ERR_CAPACITY);
    assert(count == 1u && pages[0] == 0u);
    assert(s760_sample_prefetch_plan(&s, 2048u, 10u, pages, 1u, &count) ==
           S760_PREFETCH_ERR_ARGUMENT);
    assert(s760_sample_prefetch_plan(&s, 0u, 0u, pages, 1u, &count) ==
           S760_PREFETCH_ERR_ARGUMENT);
    assert(s760_sample_prefetch_plan(&s, 0u,
           S760_PREFETCH_MAX_LOOKAHEAD_FRAMES + 1u, pages, 1u, &count) ==
           S760_PREFETCH_ERR_ARGUMENT);
}

int main(void)
{
    test_non_loop_page_boundaries();
    test_loop_wrap_and_order();
    test_cursor_after_loop_end_wraps();
    test_short_loop_deduplicates_page();
    test_capacity_and_arguments();
    puts("S-760 sample prefetch planner tests: PASS");
    return 0;
}
