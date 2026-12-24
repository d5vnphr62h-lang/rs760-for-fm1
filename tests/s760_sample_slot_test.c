#include "../firmware/common/s760_sample_slot.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef union {
    uint32_t align;
    uint8_t bytes[64];
} aligned_payload_t;

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void make_valid(aligned_payload_t *a)
{
    uint8_t *p = a->bytes;
    memset(p, 0, sizeof a->bytes);
    memcpy(p, "S7PG", 4u);
    p[4] = 1u;
    p[5] = 0u;
    put_u16(p + 6u, 537u);
    put_u32(p + 8u, 44100u);
    put_u32(p + 12u, 4u);
    p[16] = 60u;
    p[17] = 0u;
    put_u16(p + 18u, 3u);
    put_u32(p + 20u, 0u);
    put_u32(p + 24u, 0u);
    put_u32(p + 28u, 0u);
    put_u32(p + 32u, 0u);
    put_u32(p + 36u, 0u);
    put_u32(p + 40u, 8u);
    put_u16(p + 44u, 0x1234u);
    put_u16(p + 46u, 0xFEDCu);
}

static void test_valid_parse_and_raw_loop_preservation(void)
{
    aligned_payload_t a;
    s760_sample_slot_view_t v;
    make_valid(&a);
    assert(s760_sample_slot_parse(a.bytes, 52u, &v) == S760_SAMPLE_SLOT_OK);
    assert(v.sample_index == 537u);
    assert(v.pcm_sample.frames == 4u);
    assert(v.pcm_sample.sample_rate_hz == 44100u);
    assert(v.pcm_sample.root_key == 60u);
    assert(v.pcm_sample.pcm[0] == (int16_t)0x1234);
    assert(v.pcm_sample.pcm[1] == (int16_t)0xFEDC);
    assert(v.pcm_sample.loop_enabled == 0u);
    assert(v.raw_loop_mode == 0u);
}

static void test_rejects_bad_headers_and_metadata(void)
{
    aligned_payload_t a;
    s760_sample_slot_view_t v;
    make_valid(&a);
    a.bytes[0] = 'X';
    assert(s760_sample_slot_parse(a.bytes, 52u, &v) == S760_SAMPLE_SLOT_ERR_HEADER);
    make_valid(&a);
    a.bytes[4] = 2u;
    assert(s760_sample_slot_parse(a.bytes, 52u, &v) == S760_SAMPLE_SLOT_ERR_VERSION);
    make_valid(&a);
    a.bytes[5] = 1u;
    assert(s760_sample_slot_parse(a.bytes, 52u, &v) == S760_SAMPLE_SLOT_ERR_CODEC);
    make_valid(&a);
    put_u16(a.bytes + 18u, 7u);
    assert(s760_sample_slot_parse(a.bytes, 52u, &v) == S760_SAMPLE_SLOT_ERR_FLAGS);
    make_valid(&a);
    put_u32(a.bytes + 8u, 0u);
    assert(s760_sample_slot_parse(a.bytes, 52u, &v) == S760_SAMPLE_SLOT_ERR_METADATA);
    make_valid(&a);
    a.bytes[16] = 128u;
    assert(s760_sample_slot_parse(a.bytes, 52u, &v) == S760_SAMPLE_SLOT_ERR_METADATA);
    make_valid(&a);
    put_u32(a.bytes + 12u, 0u);
    assert(s760_sample_slot_parse(a.bytes, 52u, &v) == S760_SAMPLE_SLOT_ERR_METADATA);
}

static void test_rejects_frame_byte_count_overflow(void)
{
    aligned_payload_t a;
    s760_sample_slot_view_t v;
    make_valid(&a);
    put_u32(a.bytes + 12u, 0x80000000u);
    put_u32(a.bytes + 40u, 0u);
    assert(s760_sample_slot_parse(a.bytes, 52u, &v) == S760_SAMPLE_SLOT_ERR_METADATA);
}

static void test_rejects_length_and_alignment(void)
{
    aligned_payload_t a;
    s760_sample_slot_view_t v;
    make_valid(&a);
    assert(s760_sample_slot_parse(a.bytes, 51u, &v) == S760_SAMPLE_SLOT_ERR_LENGTH);
    assert(s760_sample_slot_parse(a.bytes, 53u, &v) == S760_SAMPLE_SLOT_ERR_LENGTH);
    put_u32(a.bytes + 40u, 6u);
    assert(s760_sample_slot_parse(a.bytes, 52u, &v) == S760_SAMPLE_SLOT_ERR_LENGTH);
    assert(s760_sample_slot_parse(a.bytes + 1u, 51u, &v) == S760_SAMPLE_SLOT_ERR_ALIGNMENT);
    assert(s760_sample_slot_parse(NULL, 52u, &v) == S760_SAMPLE_SLOT_ERR_ARGUMENT);
    assert(s760_sample_slot_parse(a.bytes, 52u, NULL) == S760_SAMPLE_SLOT_ERR_ARGUMENT);
}

static void test_failure_does_not_publish_partial_view(void)
{
    aligned_payload_t a;
    s760_sample_slot_view_t v;
    memset(&v, 0xA5, sizeof v);
    make_valid(&a);
    a.bytes[4] = 99u;
    assert(s760_sample_slot_parse(a.bytes, 52u, &v) == S760_SAMPLE_SLOT_ERR_VERSION);
    {
        const uint8_t *p = (const uint8_t *)&v;
        size_t i;
        for (i = 0u; i < sizeof v; ++i) assert(p[i] == 0xA5u);
    }
}

static void test_outer_header_length(void)
{
    aligned_payload_t a;
    uint32_t length = 0u;
    memset(a.bytes, 0, sizeof a.bytes);
    put_u32(a.bytes, 0x12345678u);
    put_u32(a.bytes + 4u, 2048u);
    put_u32(a.bytes + 8u, 0xAABBCCDDu);
    assert(s760_sample_slot_outer_length(a.bytes, 12u, 0x12345678u, 16372u, &length));
    assert(length == 2048u);
    assert(!s760_sample_slot_outer_length(a.bytes, 12u, 0x87654321u, 16372u, &length));
    put_u32(a.bytes + 4u, 0u);
    assert(!s760_sample_slot_outer_length(a.bytes, 12u, 0x12345678u, 16372u, &length));
    put_u32(a.bytes + 4u, 16373u);
    assert(!s760_sample_slot_outer_length(a.bytes, 12u, 0x12345678u, 16372u, &length));
    put_u32(a.bytes + 4u, 16372u);
    assert(!s760_sample_slot_outer_length(a.bytes, 11u, 0x12345678u, 16372u, &length));
    assert(!s760_sample_slot_outer_length(NULL, 12u, 0x12345678u, 16372u, &length));
}

int main(void)
{
    test_outer_header_length();
    test_valid_parse_and_raw_loop_preservation();
    test_rejects_bad_headers_and_metadata();
    test_rejects_length_and_alignment();
    test_rejects_frame_byte_count_overflow();
    test_failure_does_not_publish_partial_view();
    puts("S-760 sample slot parser tests: PASS");
    return 0;
}
