#include "../firmware/common/s760_sample_page.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void test_page_boundaries(void)
{
    s760_sample_desc_t s = {7u, 1025u, 44100u, 100u, 900u, 60u, 0, 1u};
    s760_sample_page_t p;
    assert(s760_sample_desc_valid(&s));
    assert(s760_sample_page_count(&s) == 3u);
    assert(s760_sample_page_expected(&s, 0u, &p));
    assert(p.first_frame == 0u && p.frame_count == 512u && p.byte_length == 1024u);
    assert(s760_sample_page_expected(&s, 1u, &p));
    assert(p.first_frame == 512u && p.byte_offset == 1024u && p.frame_count == 512u);
    assert(s760_sample_page_expected(&s, 2u, &p));
    assert(p.first_frame == 1024u && p.byte_offset == 2048u && p.frame_count == 1u);
    assert(p.byte_length == 2u);
    assert(!s760_sample_page_expected(&s, 3u, &p));
}

static void test_rejects_bad_metadata_and_bounds(void)
{
    s760_sample_desc_t s = {1u, 512u, 44100u, 10u, 500u, 60u, 0, 1u};
    s760_sample_page_t p;
    assert(s760_sample_page_expected(&s, 0u, &p));
    assert(s760_sample_page_valid(&s, &p, 1024u));
    assert(!s760_sample_page_valid(&s, &p, 1023u));
    p.first_frame++;
    assert(!s760_sample_page_valid(&s, &p, 1024u));
    p.first_frame--;
    p.sample_id++;
    assert(!s760_sample_page_valid(&s, &p, 1024u));
    s.sample_rate_hz = 0u;
    assert(!s760_sample_desc_valid(&s));
    s.sample_rate_hz = 44100u;
    s.loop_start = 500u;
    s.loop_end = 10u;
    assert(!s760_sample_desc_valid(&s));
}

static void test_crc32_and_page_crc(void)
{
    static const char vector[] = "123456789";
    uint8_t payload[4] = {0x00u, 0x01u, 0xFEu, 0xFFu};
    s760_sample_page_t p;
    assert(s760_sample_crc32(vector, 9u) == UINT32_C(0xCBF43926));
    memset(&p, 0, sizeof p);
    p.byte_length = sizeof payload;
    p.crc32 = s760_sample_crc32(payload, sizeof payload);
    assert(s760_sample_page_crc_valid(&p, payload, sizeof payload));
    payload[2] ^= 1u;
    assert(!s760_sample_page_crc_valid(&p, payload, sizeof payload));
    assert(!s760_sample_page_crc_valid(&p, payload, sizeof payload - 1u));
}

int main(void)
{
    test_page_boundaries();
    test_rejects_bad_metadata_and_bounds();
    test_crc32_and_page_crc();
    puts("S-760 sample page tests: PASS");
    return 0;
}
