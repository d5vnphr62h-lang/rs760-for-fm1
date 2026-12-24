#include "s760_sample_slot.h"

#include <stdint.h>

static uint16_t read_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

int s760_sample_slot_outer_length(const void *header, size_t header_length,
                                  uint32_t expected_magic, uint32_t capacity,
                                  uint32_t *payload_length)
{
    const uint8_t *p = (const uint8_t *)header;
    uint32_t length;
    if (header == NULL || payload_length == NULL ||
        header_length != S760_SAMPLE_SLOT_OUTER_HEADER_BYTES)
        return 0;
    if (read_u32_le(p) != expected_magic)
        return 0;
    length = read_u32_le(p + 4u);
    if (length == 0u || length > capacity)
        return 0;
    *payload_length = length;
    return 1;
}

s760_sample_slot_result_t s760_sample_slot_parse(
    const void *payload,
    size_t payload_length,
    s760_sample_slot_view_t *view)
{
    const uint8_t *p = (const uint8_t *)payload;
    uint32_t sample_rate, frames, pcm_bytes;
    uint16_t flags;
    s760_sample_slot_view_t parsed;

    if (payload == NULL || view == NULL)
        return S760_SAMPLE_SLOT_ERR_ARGUMENT;
    if (((uintptr_t)payload & (uintptr_t)1u) != 0u)
        return S760_SAMPLE_SLOT_ERR_ALIGNMENT;
    if (payload_length < S760_SAMPLE_SLOT_HEADER_BYTES)
        return S760_SAMPLE_SLOT_ERR_HEADER;
    if (p[0] != (uint8_t)'S' || p[1] != (uint8_t)'7' ||
        p[2] != (uint8_t)'P' || p[3] != (uint8_t)'G')
        return S760_SAMPLE_SLOT_ERR_HEADER;
    if (p[4] != S760_SAMPLE_SLOT_VERSION)
        return S760_SAMPLE_SLOT_ERR_VERSION;
    if (p[5] != S760_SAMPLE_SLOT_CODEC_PCM16_LE)
        return S760_SAMPLE_SLOT_ERR_CODEC;

    sample_rate = read_u32_le(p + 8u);
    frames = read_u32_le(p + 12u);
    flags = read_u16_le(p + 18u);
    pcm_bytes = read_u32_le(p + 40u);

    /* v1 packer currently emits both flags. Reject unknown or missing flags
     * rather than silently assigning semantics to unreviewed metadata. */
    if (flags != S760_SAMPLE_SLOT_FLAGS_SUPPORTED)
        return S760_SAMPLE_SLOT_ERR_FLAGS;
    if (sample_rate == 0u || frames == 0u ||
        frames > UINT32_MAX / 2u || p[16] > 127u)
        return S760_SAMPLE_SLOT_ERR_METADATA;
    if (pcm_bytes != frames * 2u ||
        pcm_bytes > (uint32_t)(SIZE_MAX - S760_SAMPLE_SLOT_HEADER_BYTES) ||
        payload_length != (size_t)S760_SAMPLE_SLOT_HEADER_BYTES + (size_t)pcm_bytes)
        return S760_SAMPLE_SLOT_ERR_LENGTH;

    /* Parse into a local value and publish the output only after every check
     * succeeds. Loop metadata remains raw and loop playback stays disabled. */
    parsed.sample_index = read_u16_le(p + 6u);
    parsed.raw_loop_mode = p[17];
    parsed.flags = flags;
    parsed.raw_start_point_24_8 = read_u32_le(p + 20u);
    parsed.raw_sustain_start_24_8 = read_u32_le(p + 24u);
    parsed.raw_sustain_end_24_8 = read_u32_le(p + 28u);
    parsed.raw_release_start_24_8 = read_u32_le(p + 32u);
    parsed.raw_release_end_24_8 = read_u32_le(p + 36u);
    parsed.pcm_sample.pcm = (const int16_t *)(const void *)(p + S760_SAMPLE_SLOT_HEADER_BYTES);
    parsed.pcm_sample.frames = frames;
    parsed.pcm_sample.sample_rate_hz = sample_rate;
    parsed.pcm_sample.loop_start = 0u;
    parsed.pcm_sample.loop_end = 0u;
    parsed.pcm_sample.root_key = p[16];
    parsed.pcm_sample.fine_tune_cents = 0;
    parsed.pcm_sample.loop_enabled = 0u;

    *view = parsed;
    return S760_SAMPLE_SLOT_OK;
}
