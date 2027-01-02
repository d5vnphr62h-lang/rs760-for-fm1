#include "../firmware/common/s760_sample_directory.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TEST_BYTES (24u + 32u + 2u * 28u)
static union { uint32_t align; uint8_t bytes[TEST_BYTES]; } fixture;

static void put16(uint8_t *p, uint16_t v)
{ p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v)
{ p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }
static void seal(void)
{ put32(fixture.bytes + 20u, s760_sample_directory_crc32(fixture.bytes + 24u, TEST_BYTES - 24u)); }

static void make_valid(void)
{
    uint8_t *p = fixture.bytes;
    memset(p, 0, sizeof fixture.bytes);
    memcpy(p, "S7DR", 4u);
    put16(p + 4u, 1u); put16(p + 6u, 24u);
    put16(p + 8u, 1u); put16(p + 10u, 32u);
    put32(p + 12u, 2u); put32(p + 16u, TEST_BYTES);
    put32(p + 24u, 42u); put32(p + 28u, 0u); put32(p + 32u, 2u);
    put32(p + 36u, 513u); put32(p + 40u, 44100u);
    put32(p + 44u, 100u); put32(p + 48u, 500u);
    p[52] = 60u; p[53] = 0u; put16(p + 54u, 1u);
    put32(p + 56u, 42u); put32(p + 60u, 0u); put32(p + 64u, 0u);
    put32(p + 68u, 0u); put16(p + 72u, 512u); put16(p + 74u, 0u);
    put32(p + 76u, 1024u); put32(p + 80u, 0x11111111u);
    put32(p + 84u, 42u); put32(p + 88u, 1u); put32(p + 92u, 512u);
    put32(p + 96u, 1024u); put16(p + 100u, 1u); put16(p + 102u, 0u);
    put32(p + 104u, 2u); put32(p + 108u, 0x22222222u);
    seal();
}

static void assert_failure_unchanged(s760_sample_directory_result_t expected)
{
    s760_sample_directory_t out;
    uint8_t before[sizeof out];
    memset(&out, 0xA5, sizeof out);
    memcpy(before, &out, sizeof out);
    {
        s760_sample_directory_result_t actual =
            s760_sample_directory_parse(fixture.bytes, TEST_BYTES, &out);
        if (actual != expected) {
            fprintf(stderr, "S7DR rejection mismatch: expected %d, got %d\\n",
                    (int)expected, (int)actual);
            assert(actual == expected);
        }
    }
    assert(memcmp(&out, before, sizeof out) == 0);
}

static void test_valid_multi_page_and_touching_extents(void)
{
    s760_sample_directory_t out;
    make_valid();
    assert(s760_sample_directory_parse(fixture.bytes, TEST_BYTES, &out) == S760_SAMPLE_DIRECTORY_OK);
    assert(out.sample_count == 1u && out.page_count == 2u);
    assert(out.samples[0].sample_id == 42u && out.samples[0].total_frames == 513u);
    assert(out.pages[0].frame_count == 512u && out.pages[1].first_frame == 512u);
    assert(out.pages[0].storage_offset + out.pages[0].payload_bytes == out.pages[1].storage_offset);
}

static void test_header_crc_and_length_rejection(void)
{
    make_valid(); fixture.bytes[0] = 'X'; assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_HEADER);
    make_valid(); fixture.bytes[4] = 2u; assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_VERSION);
    make_valid(); fixture.bytes[30] ^= 1u; assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_CRC);
    make_valid(); assert(s760_sample_directory_parse(fixture.bytes, TEST_BYTES - 1u,
        &(s760_sample_directory_t){0}) == S760_SAMPLE_DIRECTORY_ERR_LENGTH);
    assert(s760_sample_directory_parse(NULL, TEST_BYTES, &(s760_sample_directory_t){0}) ==
        S760_SAMPLE_DIRECTORY_ERR_ARGUMENT);
}

static void test_structural_rejection(void)
{
    make_valid(); put32(fixture.bytes + 60u, 1u); seal(); assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_PAGE);
    make_valid(); put16(fixture.bytes + 74u, 1u); seal(); assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_PAGE);
    make_valid(); put32(fixture.bytes + 68u, UINT32_MAX); seal(); assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_PAGE);
    make_valid(); put32(fixture.bytes + 96u, 1023u); seal(); assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_STORAGE);
    make_valid(); put16(fixture.bytes + 54u, 2u); seal(); assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_SAMPLE);
    make_valid(); put32(fixture.bytes + 44u, 513u); put32(fixture.bytes + 48u, 10u);
    seal(); assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_SAMPLE);
    make_valid(); put32(fixture.bytes + 92u, 511u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_PAGE);
    make_valid(); put32(fixture.bytes + 96u, UINT32_MAX - 1u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_PAGE);
    make_valid(); put32(fixture.bytes + 68u, 100u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_STORAGE);
    make_valid(); put32(fixture.bytes + 56u, 99u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_PAGE);
    make_valid(); put32(fixture.bytes + 88u, 2u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_PAGE);
    make_valid(); put32(fixture.bytes + 92u, 511u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_PAGE);
    make_valid(); put16(fixture.bytes + 100u, 0u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_PAGE);
    make_valid(); put16(fixture.bytes + 100u, 513u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_PAGE);
    make_valid(); put32(fixture.bytes + 104u, 4u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_PAGE);
    make_valid(); put32(fixture.bytes + 40u, 192001u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_SAMPLE);
    make_valid(); fixture.bytes[52] = 128u; seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_SAMPLE);
    make_valid(); fixture.bytes[53] = 101u; seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_SAMPLE);
    make_valid(); put16(fixture.bytes + 54u, 2u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_SAMPLE);
    make_valid(); put32(fixture.bytes + 32u, 0u); seal();
    assert_failure_unchanged(S760_SAMPLE_DIRECTORY_ERR_SAMPLE);
}

static void test_maximum_page_capacity(void)
{
    enum { MAX_BYTES = 24u + 32u + 512u * 28u };
    static union { uint32_t align; uint8_t bytes[MAX_BYTES]; } max_fixture;
    static s760_sample_directory_t out;
    uint32_t i;
    memset(max_fixture.bytes, 0, sizeof max_fixture.bytes);
    memcpy(max_fixture.bytes, "S7DR", 4u);
    put16(max_fixture.bytes + 4u, 1u);
    put16(max_fixture.bytes + 6u, 24u);
    put16(max_fixture.bytes + 8u, 1u);
    put16(max_fixture.bytes + 10u, 32u);
    put32(max_fixture.bytes + 12u, 512u);
    put32(max_fixture.bytes + 16u, MAX_BYTES);
    put32(max_fixture.bytes + 24u, 1u);
    put32(max_fixture.bytes + 28u, 0u);
    put32(max_fixture.bytes + 32u, 512u);
    put32(max_fixture.bytes + 36u, 512u);
    put32(max_fixture.bytes + 40u, 44100u);
    max_fixture.bytes[52] = 60u;
    for (i = 0u; i < 512u; ++i) {
        uint8_t *pg = max_fixture.bytes + 56u + i * 28u;
        put32(pg, 1u);
        put32(pg + 4u, i);
        put32(pg + 8u, i);
        put32(pg + 12u, i * 2u);
        put16(pg + 16u, 1u);
        put32(pg + 20u, 2u);
        put32(pg + 24u, i ^ UINT32_C(0xA5A5A5A5));
    }
    put32(max_fixture.bytes + 20u,
          s760_sample_directory_crc32(max_fixture.bytes + 24u, MAX_BYTES - 24u));
    assert(s760_sample_directory_parse(max_fixture.bytes, MAX_BYTES, &out) ==
           S760_SAMPLE_DIRECTORY_OK);
    assert(out.sample_count == 1u && out.page_count == 512u);
    assert(out.pages[511].page_index == 511u);
    assert(out.pages[511].first_frame == 511u);

    /* Adversarial maximum-capacity overlap: the final page aliases page 0. */
    put32(max_fixture.bytes + 56u + 511u * 28u + 12u, 0u);
    put32(max_fixture.bytes + 20u,
          s760_sample_directory_crc32(max_fixture.bytes + 24u, MAX_BYTES - 24u));
    memset(&out, 0x5A, sizeof out);
    {
        uint8_t before[sizeof out];
        memcpy(before, &out, sizeof out);
        assert(s760_sample_directory_parse(max_fixture.bytes, MAX_BYTES, &out) ==
               S760_SAMPLE_DIRECTORY_ERR_STORAGE);
        assert(memcmp(&out, before, sizeof out) == 0);
    }
}

static void test_header_fields_and_two_sample_partition(void)
{
    enum { TWO_BYTES = 24u + 2u * 32u + 2u * 28u };
    static union { uint32_t align; uint8_t bytes[TWO_BYTES]; } two;
    s760_sample_directory_t out;
    uint8_t *p = two.bytes;
    uint32_t crc;

    make_valid(); put16(fixture.bytes + 6u, 23u);
    assert(s760_sample_directory_parse(fixture.bytes, TEST_BYTES, &out) ==
           S760_SAMPLE_DIRECTORY_ERR_HEADER);
    make_valid(); put16(fixture.bytes + 10u, 31u);
    assert(s760_sample_directory_parse(fixture.bytes, TEST_BYTES, &out) ==
           S760_SAMPLE_DIRECTORY_ERR_HEADER);
    make_valid(); put32(fixture.bytes + 16u, TEST_BYTES - 1u);
    assert(s760_sample_directory_parse(fixture.bytes, TEST_BYTES, &out) ==
           S760_SAMPLE_DIRECTORY_ERR_LENGTH);

    memset(p, 0, TWO_BYTES);
    memcpy(p, "S7DR", 4u);
    put16(p + 4u, 1u); put16(p + 6u, 24u);
    put16(p + 8u, 2u); put16(p + 10u, 32u);
    put32(p + 12u, 2u); put32(p + 16u, TWO_BYTES);
    /* Two valid sample records, each owning one page. */
    put32(p + 24u, 10u); put32(p + 28u, 0u); put32(p + 32u, 1u);
    put32(p + 36u, 1u); put32(p + 40u, 44100u); p[52] = 60u;
    put32(p + 56u, 20u); put32(p + 60u, 1u); put32(p + 64u, 1u);
    put32(p + 68u, 1u); put32(p + 72u, 44100u); p[84] = 61u;
    put32(p + 88u, 10u); put32(p + 92u, 0u); put32(p + 96u, 0u);
    put32(p + 100u, 0u); put16(p + 104u, 1u); put32(p + 108u, 2u);
    put32(p + 116u, 20u); put32(p + 120u, 0u); put32(p + 124u, 0u);
    put32(p + 128u, 2u); put16(p + 132u, 1u); put32(p + 136u, 2u);
    crc = s760_sample_directory_crc32(p + 24u, TWO_BYTES - 24u);
    put32(p + 20u, crc);
    assert(s760_sample_directory_parse(p, TWO_BYTES, &out) == S760_SAMPLE_DIRECTORY_OK);
    assert(out.sample_count == 2u && out.page_count == 2u);

    /* Duplicate IDs and a broken page-table partition are both rejected. */
    put32(p + 56u, 10u);
    put32(p + 20u, s760_sample_directory_crc32(p + 24u, TWO_BYTES - 24u));
    assert(s760_sample_directory_parse(p, TWO_BYTES, &out) ==
           S760_SAMPLE_DIRECTORY_ERR_SAMPLE);
    put32(p + 56u, 20u);
    put32(p + 60u, 0u);
    put32(p + 20u, s760_sample_directory_crc32(p + 24u, TWO_BYTES - 24u));
    assert(s760_sample_directory_parse(p, TWO_BYTES, &out) ==
           S760_SAMPLE_DIRECTORY_ERR_SAMPLE);
}

static void test_declared_limits_and_empty_counts(void)
{
    s760_sample_directory_t out;
    make_valid(); put16(fixture.bytes + 8u, (uint16_t)(S760_SAMPLE_DIRECTORY_MAX_SAMPLES + 1u));
    assert(s760_sample_directory_parse(fixture.bytes, TEST_BYTES, &out) == S760_SAMPLE_DIRECTORY_ERR_LIMIT);
    make_valid(); put32(fixture.bytes + 12u, S760_SAMPLE_DIRECTORY_MAX_PAGES + 1u);
    assert(s760_sample_directory_parse(fixture.bytes, TEST_BYTES, &out) == S760_SAMPLE_DIRECTORY_ERR_LIMIT);
    make_valid(); put16(fixture.bytes + 8u, 0u);
    assert(s760_sample_directory_parse(fixture.bytes, TEST_BYTES, &out) == S760_SAMPLE_DIRECTORY_ERR_LENGTH);
    make_valid(); put32(fixture.bytes + 12u, 0u);
    assert(s760_sample_directory_parse(fixture.bytes, TEST_BYTES, &out) == S760_SAMPLE_DIRECTORY_ERR_LENGTH);
}

int main(void)
{
    assert(s760_sample_directory_crc32("123456789", 9u) == UINT32_C(0xCBF43926));
    assert(s760_sample_directory_crc32(NULL, 0u) == UINT32_C(0));
    test_valid_multi_page_and_touching_extents();
    test_header_crc_and_length_rejection();
    test_structural_rejection();
    test_maximum_page_capacity();
    test_header_fields_and_two_sample_partition();
    test_declared_limits_and_empty_counts();
    puts("S-760 sample directory parser tests: PASS");
    return 0;
}
