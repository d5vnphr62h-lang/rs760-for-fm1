#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "s760_sample_page.h"

typedef union {
    uint32_t align;
    uint8_t bytes[S760_SAMPLE_PAGE_HEADER_BYTES + 8u];
} aligned_page_t;

static void put_le16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void put_le32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static void make_page(aligned_page_t *page)
{
    memset(page, 0, sizeof *page);
    page->bytes[0] = 'S';
    page->bytes[1] = '7';
    page->bytes[2] = 'P';
    page->bytes[3] = 'G';
    page->bytes[4] = S760_SAMPLE_PAGE_VERSION;
    page->bytes[5] = S760_SAMPLE_PAGE_CODEC_PCM16_LE;
    put_le16(page->bytes + 6u, 7u);
    put_le32(page->bytes + 8u, 44100u);
    put_le32(page->bytes + 12u, 4u);
    page->bytes[16] = 60u;
    page->bytes[17] = 2u;
    put_le16(page->bytes + 18u, S760_SAMPLE_PAGE_FLAGS_V1);
    put_le32(page->bytes + 20u, 1u << 8);
    put_le32(page->bytes + 24u, 1u << 8);
    put_le32(page->bytes + 28u, 3u << 8);
    put_le32(page->bytes + 32u, 0u);
    put_le32(page->bytes + 36u, 0u);
    put_le32(page->bytes + 40u, 8u);
    page->bytes[44] = 0x00u; page->bytes[45] = 0x10u;
    page->bytes[46] = 0x00u; page->bytes[47] = 0x20u;
    page->bytes[48] = 0x00u; page->bytes[49] = 0x10u;
    page->bytes[50] = 0x00u; page->bytes[51] = 0x00u;
}

static void test_valid_page(void)
{
    aligned_page_t page;
    s760_pcm_sample_t sample = {0};
    s760_sample_page_info_t info = {0};

    make_page(&page);
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 7u,
                                  &sample, &info) == 0);
    assert(sample.pcm == (const int16_t *)(const void *)(page.bytes + 44u));
    assert(sample.frames == 4u);
    assert(sample.sample_rate_hz == 44100u);
    assert(sample.root_key == 60u);
    assert(sample.loop_enabled == 0u);
    assert(sample.loop_start == 0u && sample.loop_end == 0u);
    assert(sample.pcm[0] == 4096 && sample.pcm[1] == 8192);
    assert(info.sample_index == 7u);
    assert(info.loop_mode_raw == 2u);
    assert(info.flags == S760_SAMPLE_PAGE_FLAGS_V1);
    assert(info.start_point_24_8 == (1u << 8));
    assert(info.sustain_loop_start_24_8 == (1u << 8));
    assert(info.sustain_loop_end_24_8 == (3u << 8));
    assert(info.pcm_bytes == 8u);
    assert(s760_pcm_sample_valid(&sample));
}

static void test_rejects_bad_headers_and_contracts(void)
{
    aligned_page_t page;
    s760_pcm_sample_t sample = {0};
    s760_sample_page_info_t info = {0};

    make_page(&page);
    page.bytes[0] = 'X';
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 7u, &sample, &info) == -1);

    make_page(&page);
    page.bytes[4] = 2u;
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 7u, &sample, &info) == -1);

    make_page(&page);
    page.bytes[5] = 1u;
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 7u, &sample, &info) == -1);

    make_page(&page);
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 8u, &sample, &info) == -1);

    make_page(&page);
    put_le32(page.bytes + 8u, 0u);
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 7u, &sample, &info) == -1);

    make_page(&page);
    put_le32(page.bytes + 12u, 0u);
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 7u, &sample, &info) == -1);

    make_page(&page);
    page.bytes[16] = 128u;
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 7u, &sample, &info) == -1);

    make_page(&page);
    put_le16(page.bytes + 18u, 1u);
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 7u, &sample, &info) == -1);

    make_page(&page);
    put_le32(page.bytes + 40u, 6u);
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 7u, &sample, &info) == -1);

    make_page(&page);
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes - 1u, 7u, &sample, &info) == -1);

    make_page(&page);
    assert(s760_sample_page_parse(page.bytes, S760_SAMPLE_PAGE_MAX_PAYLOAD_BYTES + 1u,
                                  7u, &sample, &info) == -1);

    make_page(&page);
    put_le32(page.bytes + 20u, 5u << 8);
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 7u, &sample, &info) == -1);
}

static void test_rejects_unaligned_pcm_and_nulls(void)
{
    aligned_page_t page;
    union {
        uint32_t align;
        uint8_t bytes[sizeof page.bytes + 1u];
    } unaligned;
    s760_pcm_sample_t sample = {0};

    make_page(&page);
    memcpy(unaligned.bytes + 1u, page.bytes, sizeof page.bytes);
    assert(s760_sample_page_parse(unaligned.bytes + 1u, sizeof page.bytes,
                                  7u, &sample, NULL) == -1);
    assert(s760_sample_page_parse(NULL, sizeof page.bytes, 7u, &sample, NULL) == -1);
    assert(s760_sample_page_parse(page.bytes, sizeof page.bytes, 7u, NULL, NULL) == -1);
    assert(s760_sample_page_parse(page.bytes, 10u, 7u, &sample, NULL) == -1);
}

int main(void)
{
    test_valid_page();
    test_rejects_bad_headers_and_contracts();
    test_rejects_unaligned_pcm_and_nulls();
    return 0;
}
