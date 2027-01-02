#include "../firmware/common/s760_s7bc.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define DIR_BYTES (24u + 32u + 28u)
#define PAYLOAD_BYTES 4u
#define TOTAL_BYTES (32u + DIR_BYTES + PAYLOAD_BYTES)
static union { uint32_t align; uint8_t bytes[TOTAL_BYTES + 1u]; } fixture;

static void put16(uint8_t *p, uint16_t v)
{ p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v)
{ p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24); }

static void make_valid(void)
{
    uint8_t *h = fixture.bytes;
    uint8_t *d = h + 32u;
    uint8_t *pg = d + 56u;
    uint8_t *payload = d + DIR_BYTES;
    memset(h, 0, sizeof fixture.bytes);
    memcpy(h, "S7BC", 4u);
    put16(h + 4u, 1u); put16(h + 6u, 32u);
    put32(h + 8u, DIR_BYTES); put32(h + 12u, PAYLOAD_BYTES);
    memcpy(d, "S7DR", 4u);
    put16(d + 4u, 1u); put16(d + 6u, 24u);
    put16(d + 8u, 1u); put16(d + 10u, 32u);
    put32(d + 12u, 1u); put32(d + 16u, DIR_BYTES);
    put32(d + 24u, 7u); put32(d + 28u, 0u); put32(d + 32u, 1u);
    put32(d + 36u, 2u); put32(d + 40u, 44100u);
    d[52] = 60u;
    payload[0] = 0x11u; payload[1] = 0x22u;
    payload[2] = 0x33u; payload[3] = 0x44u;
    put32(pg, 7u); put32(pg + 4u, 0u); put32(pg + 8u, 0u);
    put32(pg + 12u, 0u); put16(pg + 16u, 2u);
    put32(pg + 20u, 4u);
    put32(pg + 24u, s760_sample_directory_crc32(payload, 4u));
    put32(d + 20u, s760_sample_directory_crc32(d + 24u, DIR_BYTES - 24u));
    put32(h + 16u, s760_sample_directory_crc32(d, DIR_BYTES));
    put32(h + 20u, s760_sample_directory_crc32(payload, PAYLOAD_BYTES));
}

static void test_valid(void)
{
    s760_sample_directory_t scratch;
    s760_s7bc_view_t view;
    make_valid();
    memset(&view, 0xA5, sizeof view);
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, &view) == S760_S7BC_OK);
    assert(view.directory == &scratch);
    assert(view.payload_bytes == PAYLOAD_BYTES);
    assert(view.payload[0] == 0x11u && view.payload[3] == 0x44u);
    assert(view.directory->samples[0].sample_id == 7u);
}

static void test_rejections_preserve_view(void)
{
    s760_sample_directory_t scratch;
    s760_s7bc_view_t view, before;
    make_valid(); memset(&view, 0x5A, sizeof view); before = view;

    assert(s760_s7bc_validate(NULL, TOTAL_BYTES, &scratch, &view) == S760_S7BC_ERR_ARGUMENT);
    assert(memcmp(&view, &before, sizeof view) == 0);
    make_valid();
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, NULL, &view) == S760_S7BC_ERR_ARGUMENT);
    assert(memcmp(&view, &before, sizeof view) == 0);
    make_valid();
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, NULL) == S760_S7BC_ERR_ARGUMENT);
    assert(memcmp(&view, &before, sizeof view) == 0);
    fixture.bytes[0] = 'X';
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, &view) == S760_S7BC_ERR_HEADER);
    assert(memcmp(&view, &before, sizeof view) == 0);

    make_valid(); fixture.bytes[4] = 2u;
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, &view) == S760_S7BC_ERR_VERSION);
    assert(memcmp(&view, &before, sizeof view) == 0);

    make_valid(); fixture.bytes[24] = 1u;
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, &view) == S760_S7BC_ERR_HEADER);
    assert(memcmp(&view, &before, sizeof view) == 0);

    make_valid(); fixture.bytes[28] = 1u;
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, &view) == S760_S7BC_ERR_HEADER);
    assert(memcmp(&view, &before, sizeof view) == 0);

    make_valid(); put32(fixture.bytes + 12u, S760_S7BC_MAX_PAYLOAD_BYTES + 1u);
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, &view) == S760_S7BC_ERR_LIMIT);
    assert(memcmp(&view, &before, sizeof view) == 0);

    make_valid(); fixture.bytes[32u + 24u] ^= 1u;
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, &view) == S760_S7BC_ERR_DIRECTORY_CRC);
    assert(memcmp(&view, &before, sizeof view) == 0);

    make_valid();
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES - 1u, &scratch, &view) == S760_S7BC_ERR_LENGTH);
    assert(memcmp(&view, &before, sizeof view) == 0);
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES + 1u, &scratch, &view) == S760_S7BC_ERR_LENGTH);
    assert(memcmp(&view, &before, sizeof view) == 0);

    make_valid(); fixture.bytes[32u + DIR_BYTES] ^= 0x80u;
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, &view) == S760_S7BC_ERR_PAYLOAD_CRC);
    assert(memcmp(&view, &before, sizeof view) == 0);

    /* A structurally invalid S7DR page entry must not publish a view even
     * when both the inner directory CRC and outer directory CRC are valid. */
    make_valid();
    fixture.bytes[32u + 56u + 18u] = 1u; /* non-zero page reserved field */
    put32(fixture.bytes + 32u + 20u,
          s760_sample_directory_crc32(fixture.bytes + 32u + 24u, DIR_BYTES - 24u));
    put32(fixture.bytes + 16u,
          s760_sample_directory_crc32(fixture.bytes + 32u, DIR_BYTES));
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, &view) == S760_S7BC_ERR_DIRECTORY);
    assert(memcmp(&view, &before, sizeof view) == 0);

    make_valid(); put32(fixture.bytes + 32u + 56u + 12u, 4u);
    put32(fixture.bytes + 32u + 20u,
          s760_sample_directory_crc32(fixture.bytes + 56u, DIR_BYTES - 24u));
    put32(fixture.bytes + 16u,
          s760_sample_directory_crc32(fixture.bytes + 32u, DIR_BYTES));
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, &view) == S760_S7BC_ERR_EXTENT);
    assert(memcmp(&view, &before, sizeof view) == 0);

    make_valid(); fixture.bytes[32u + 56u + 24u] ^= 1u;
    put32(fixture.bytes + 32u + 20u,
          s760_sample_directory_crc32(fixture.bytes + 56u, DIR_BYTES - 24u));
    put32(fixture.bytes + 16u,
          s760_sample_directory_crc32(fixture.bytes + 32u, DIR_BYTES));
    assert(s760_s7bc_validate(fixture.bytes, TOTAL_BYTES, &scratch, &view) == S760_S7BC_ERR_PAGE_CRC);
    assert(memcmp(&view, &before, sizeof view) == 0);
}

int main(void)
{
    test_valid();
    test_rejections_preserve_view();
    puts("S-760 S7BC container tests: PASS");
    return 0;
}
