#include "../firmware/common/s760_sample_directory.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define SAMPLE_COUNT 1u
#define PAGE_COUNT S760_SAMPLE_DIRECTORY_MAX_PAGES
#define FIXTURE_BYTES (S760_SAMPLE_DIRECTORY_HEADER_BYTES + \
    S760_SAMPLE_DIRECTORY_SAMPLE_ENTRY_BYTES + \
    PAGE_COUNT * S760_SAMPLE_DIRECTORY_PAGE_ENTRY_BYTES)

static union {
    uint32_t align;
    uint8_t bytes[FIXTURE_BYTES];
} fixture;
static s760_sample_directory_t parsed;
static uint16_t order[PAGE_COUNT];
static uint32_t sort_comparisons;
static uint32_t range_comparisons;

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint8_t *page_entry(uint32_t i)
{
    return fixture.bytes + 24u + 32u + i * 28u;
}

static uint32_t page_offset(uint16_t i)
{
    const uint8_t *p = page_entry(i);
    return (uint32_t)p[12] | ((uint32_t)p[13] << 8) |
           ((uint32_t)p[14] << 16) | ((uint32_t)p[15] << 24);
}

static uint32_t page_bytes(uint16_t i)
{
    const uint8_t *p = page_entry(i);
    return (uint32_t)p[20] | ((uint32_t)p[21] << 8) |
           ((uint32_t)p[22] << 16) | ((uint32_t)p[23] << 24);
}

static int index_less(uint16_t a, uint16_t b)
{
    uint32_t ao = page_offset(a), bo = page_offset(b);
    ++sort_comparisons;
    return ao < bo || (ao == bo && a < b);
}

static void sift_down(uint16_t *a, uint32_t root, uint32_t end)
{
    while (root * 2u + 1u < end) {
        uint32_t child = root * 2u + 1u;
        uint32_t swap_index = root;
        if (index_less(a[swap_index], a[child])) swap_index = child;
        if (child + 1u < end && index_less(a[swap_index], a[child + 1u]))
            swap_index = child + 1u;
        if (swap_index == root) return;
        {
            uint16_t tmp = a[root];
            a[root] = a[swap_index];
            a[swap_index] = tmp;
        }
        root = swap_index;
    }
}

/* Benchmark-only candidate: heapsort page indexes, then check adjacent
 * storage extents. It does not modify the production parser or page table. */
static int candidate_has_overlap(void)
{
    uint32_t i;
    for (i = 0u; i < PAGE_COUNT; ++i) order[i] = (uint16_t)i;
    for (i = PAGE_COUNT / 2u; i > 0u; --i)
        sift_down(order, i - 1u, PAGE_COUNT);
    for (i = PAGE_COUNT; i > 1u; --i) {
        uint16_t tmp = order[0];
        order[0] = order[i - 1u];
        order[i - 1u] = tmp;
        sift_down(order, 0u, i - 1u);
    }
    for (i = 1u; i < PAGE_COUNT; ++i) {
        uint16_t previous = order[i - 1u], current = order[i];
        ++range_comparisons;
        if (page_offset(current) <
            page_offset(previous) + page_bytes(previous))
            return 1;
    }
    return 0;
}

static void make_fixture(void)
{
    uint32_t i;
    uint8_t *p = fixture.bytes;
    memset(p, 0, sizeof fixture.bytes);
    memcpy(p, "S7DR", 4u);
    put16(p + 4u, S760_SAMPLE_DIRECTORY_VERSION);
    put16(p + 6u, S760_SAMPLE_DIRECTORY_HEADER_BYTES);
    put16(p + 8u, SAMPLE_COUNT);
    put16(p + 10u, S760_SAMPLE_DIRECTORY_SAMPLE_ENTRY_BYTES);
    put32(p + 12u, PAGE_COUNT);
    put32(p + 16u, FIXTURE_BYTES);
    put32(p + 24u, 42u);
    put32(p + 28u, 0u);
    put32(p + 32u, PAGE_COUNT);
    put32(p + 36u, PAGE_COUNT);
    put32(p + 40u, 44100u);
    p[52] = 60u;
    for (i = 0u; i < PAGE_COUNT; ++i) {
        uint8_t *e = page_entry(i);
        put32(e, 42u);
        put32(e + 4u, i);
        put32(e + 8u, i);
        put32(e + 12u, i * 2u);
        put16(e + 16u, 1u);
        put32(e + 20u, 2u);
        put32(e + 24u, 0u);
    }
    put32(p + 20u, s760_sample_directory_crc32(p + 24u,
                                                FIXTURE_BYTES - 24u));
}

static void reseal(void)
{
    put32(fixture.bytes + 20u,
          s760_sample_directory_crc32(fixture.bytes + 24u,
                                      FIXTURE_BYTES - 24u));
}

static void assert_case(uint32_t overlap_index, int expect_overlap)
{
    s760_sample_directory_result_t result;
    make_fixture();
    if (expect_overlap) {
        /* Place the selected page over page zero. The test positions the
         * overlapping record at the start, middle or end of page-table order. */
        put32(page_entry(overlap_index) + 12u, 0u);
        reseal();
    }
    sort_comparisons = 0u;
    range_comparisons = 0u;
    result = s760_sample_directory_parse(fixture.bytes, FIXTURE_BYTES, &parsed);
    assert(candidate_has_overlap() == expect_overlap);
    assert((result == S760_SAMPLE_DIRECTORY_ERR_STORAGE) == expect_overlap);
}

int main(void)
{
    clock_t start, finish;
    s760_sample_directory_result_t result;
    uint32_t current_pairs = PAGE_COUNT * (PAGE_COUNT - 1u) / 2u;

    make_fixture();
    start = clock();
    result = s760_sample_directory_parse(fixture.bytes, FIXTURE_BYTES, &parsed);
    finish = clock();
    assert(result == S760_SAMPLE_DIRECTORY_OK);
    printf("current parser valid-512 host CPU ticks: %lu\n",
           (unsigned long)(finish - start));

    assert_case(1u, 1);
    assert_case(PAGE_COUNT / 2u, 1);
    assert_case(PAGE_COUNT - 1u, 1);
    assert_case(0u, 0);

    make_fixture();
    sort_comparisons = 0u;
    range_comparisons = 0u;
    assert(candidate_has_overlap() == 0);
    printf("candidate heapsort comparator calls: %lu; adjacent range checks: %lu\n",
           (unsigned long)sort_comparisons,
           (unsigned long)range_comparisons);
    printf("current worst-case pair bound: %lu\n", (unsigned long)current_pairs);
    puts("S-760 512-page parser benchmark/overlap characterization: PASS");
    return 0;
}
