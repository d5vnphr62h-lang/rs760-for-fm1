#include "s760_sample_page.h"

#include <stddef.h>

static uint16_t read_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

int s760_sample_page_parse(const uint8_t *payload,
                           uint32_t payload_length,
                           uint16_t expected_sample_index,
                           s760_pcm_sample_t *sample,
                           s760_sample_page_info_t *info)
{
    s760_pcm_sample_t parsed = {0};
    s760_sample_page_info_t metadata;
    uint16_t sample_index, flags;
    uint32_t rate, frames, pcm_bytes, frame_limit;
    const uint8_t *pcm_bytes_ptr;

    if (payload == NULL || sample == NULL ||
        payload_length < S760_SAMPLE_PAGE_HEADER_BYTES ||
        payload_length > S760_SAMPLE_PAGE_MAX_PAYLOAD_BYTES)
        return -1;

    if (payload[0] != 'S' || payload[1] != '7' ||
        payload[2] != 'P' || payload[3] != 'G' ||
        payload[4] != S760_SAMPLE_PAGE_VERSION ||
        payload[5] != S760_SAMPLE_PAGE_CODEC_PCM16_LE)
        return -1;

    sample_index = read_le16(payload + 6u);
    rate = read_le32(payload + 8u);
    frames = read_le32(payload + 12u);
    flags = read_le16(payload + 18u);
    pcm_bytes = read_le32(payload + 40u);

    if (sample_index != expected_sample_index || rate == 0u || frames == 0u ||
        payload[16] > 127u || flags != S760_SAMPLE_PAGE_FLAGS_V1 ||
        frames > UINT32_MAX / 256u || frames > UINT32_MAX / 2u ||
        pcm_bytes != frames * 2u ||
        pcm_bytes != payload_length - S760_SAMPLE_PAGE_HEADER_BYTES)
        return -1;

    pcm_bytes_ptr = payload + S760_SAMPLE_PAGE_HEADER_BYTES;
    if (((uintptr_t)pcm_bytes_ptr & (sizeof(int16_t) - 1u)) != 0u)
        return -1;

    frame_limit = frames << 8;
    metadata.sample_index = sample_index;
    metadata.loop_mode_raw = payload[17];
    metadata.flags = flags;
    metadata.start_point_24_8 = read_le32(payload + 20u);
    metadata.sustain_loop_start_24_8 = read_le32(payload + 24u);
    metadata.sustain_loop_end_24_8 = read_le32(payload + 28u);
    metadata.release_loop_start_24_8 = read_le32(payload + 32u);
    metadata.release_loop_end_24_8 = read_le32(payload + 36u);
    metadata.pcm_bytes = pcm_bytes;

    if (metadata.start_point_24_8 > frame_limit ||
        metadata.sustain_loop_start_24_8 > frame_limit ||
        metadata.sustain_loop_end_24_8 > frame_limit ||
        metadata.release_loop_start_24_8 > frame_limit ||
        metadata.release_loop_end_24_8 > frame_limit)
        return -1;

    parsed.pcm = (const int16_t *)(const void *)pcm_bytes_ptr;
    parsed.frames = frames;
    parsed.sample_rate_hz = rate;
    parsed.loop_start = 0u;
    parsed.loop_end = 0u;
    parsed.root_key = payload[16];
    parsed.fine_tune_cents = 0;
    parsed.loop_enabled = 0u;

    if (!s760_pcm_sample_valid(&parsed))
        return -1;

    *sample = parsed;
    if (info != NULL)
        *info = metadata;
    return 0;
}
