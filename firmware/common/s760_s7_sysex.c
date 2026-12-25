#include "s760_s7_sysex.h"
#include <string.h>

#define S7_FIXED_BYTES 21u
#define S7_CRC_BYTES 3u
#define S7_F0 0xF0u
#define S7_F7 0xF7u
#define S7_MANUFACTURER 0x7Du
#define S7_ID0 0x53u
#define S7_ID1 0x37u

static uint32_t get7(const uint8_t *p, unsigned n)
{
    uint32_t v = 0u;
    unsigned i;
    for (i = 0u; i < n; ++i) v = (v << 7) | (uint32_t)p[i];
    return v;
}

static void put7(uint8_t *p, unsigned n, uint32_t v)
{
    unsigned i;
    for (i = n; i > 0u; --i) {
        p[i - 1u] = (uint8_t)(v & 0x7Fu);
        v >>= 7;
    }
}

static uint16_t get16le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint16_t s760_s7_crc16(const uint8_t *data, size_t bytes)
{
    uint16_t crc = 0xFFFFu;
    size_t i;
    unsigned bit;
    for (i = 0u; i < bytes; ++i) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (bit = 0u; bit < 8u; ++bit)
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
                                  : (uint16_t)(crc << 1);
    }
    return crc;
}

uint32_t s760_s7_crc32(const uint8_t *data, size_t bytes)
{
    uint32_t crc = UINT32_C(0xFFFFFFFF);
    size_t i;
    unsigned bit;
    for (i = 0u; i < bytes; ++i) {
        crc ^= data[i];
        for (bit = 0u; bit < 8u; ++bit)
            crc = (crc & 1u) ? ((crc >> 1) ^ UINT32_C(0xEDB88320)) : (crc >> 1);
    }
    return crc ^ UINT32_C(0xFFFFFFFF);
}

static size_t unpack7(const uint8_t *src, size_t src_bytes,
                      uint8_t *dst, size_t dst_bytes)
{
    size_t si = 0u, di = 0u;
    while (si < src_bytes && di < dst_bytes) {
        uint8_t high = src[si++];
        size_t remaining = dst_bytes - di;
        unsigned group = remaining < 7u ? (unsigned)remaining : 7u;
        unsigned j;
        if ((high >> group) != 0u) return 0u;
        for (j = 0u; j < group; ++j)
            dst[di++] = (uint8_t)(src[si++] | (((high >> j) & 1u) << 7));
    }
    return (si == src_bytes && di == dst_bytes) ? di : 0u;
}

static size_t pack7(const uint8_t *src, size_t src_bytes,
                    uint8_t *dst, size_t dst_capacity)
{
    size_t si = 0u, di = 0u;
    while (si < src_bytes) {
        size_t high_at = di++;
        uint8_t high = 0u;
        unsigned j;
        if (di > dst_capacity) return 0u;
        for (j = 0u; j < 7u && si < src_bytes; ++j) {
            uint8_t b = src[si++];
            high |= (uint8_t)(((b >> 7) & 1u) << j);
            if (di >= dst_capacity) return 0u;
            dst[di++] = (uint8_t)(b & 0x7Fu);
        }
        dst[high_at] = high;
    }
    return di;
}

typedef struct {
    uint8_t version, command, slot;
    uint32_t session, offset;
    uint16_t sequence, raw_length;
    uint8_t payload[S760_S7_DATA_MAX];
} s7_frame_t;

static int parse_frame(const uint8_t *m, size_t n, s7_frame_t *f)
{
    size_t enc_bytes, payload_bytes;
    uint16_t crc, got;
    size_t i;
    if (m == NULL || f == NULL || n < S7_FIXED_BYTES || n > S760_S7_FRAME_MAX)
        return 0;
    if (m[0] != S7_F0 || m[1] != S7_MANUFACTURER || m[2] != S7_ID0 ||
        m[3] != S7_ID1 || m[n - 1u] != S7_F7) return 0;
    for (i = 1u; i + 1u < n; ++i) if (m[i] > 0x7Fu) return 0;
    f->version = m[4]; f->command = m[5];
    f->session = get7(&m[6], 3u);
    f->sequence = (uint16_t)get7(&m[9], 2u);
    f->slot = m[11]; f->offset = get7(&m[12], 3u);
    f->raw_length = (uint16_t)get7(&m[15], 2u);
    if (f->raw_length > S760_S7_DATA_MAX) return 0;
    enc_bytes = n - S7_FIXED_BYTES;
    payload_bytes = (size_t)f->raw_length + ((size_t)f->raw_length + 6u) / 7u;
    if (enc_bytes != payload_bytes) return 0;
    if (f->raw_length != 0u &&
        unpack7(&m[17], enc_bytes, f->payload, f->raw_length) == 0u) return 0;
    crc = s760_s7_crc16(&m[4], n - 4u - S7_CRC_BYTES - 1u);
    {
        uint32_t encoded_crc = get7(&m[n - 4u], 3u);
        if (encoded_crc > UINT16_MAX) return 0;
        got = (uint16_t)encoded_crc;
    }
    return crc == got;
}

static size_t make_reply(const s7_frame_t *request, uint8_t command,
                         uint8_t status, uint32_t received,
                         uint8_t *out, size_t cap)
{
    uint8_t payload[4];
    size_t enc, total;
    uint16_t crc;
    if (out == NULL || cap < S7_FIXED_BYTES + 6u) return 0u;
    payload[0] = status;
    put7(&payload[1], 3u, received);
    out[0] = S7_F0; out[1] = S7_MANUFACTURER;
    out[2] = S7_ID0; out[3] = S7_ID1;
    out[4] = S760_S7_VERSION; out[5] = command;
    put7(&out[6], 3u, request->session);
    put7(&out[9], 2u, request->sequence);
    out[11] = request->slot;
    put7(&out[12], 3u, received);
    put7(&out[15], 2u, sizeof payload);
    enc = pack7(payload, sizeof payload, &out[17], cap - 17u - S7_CRC_BYTES - 1u);
    if (enc == 0u) return 0u;
    total = 17u + enc + S7_CRC_BYTES + 1u;
    crc = s760_s7_crc16(&out[4], total - 4u - S7_CRC_BYTES - 1u);
    put7(&out[total - 4u], 3u, crc);
    out[total - 1u] = S7_F7;
    return total;
}

static int loop_pair_valid(uint32_t start, uint32_t end, uint32_t frame_limit)
{
    if ((start == 0u) != (end == 0u)) return 0;
    if (start == 0u) return 1;
    return start < end && end <= frame_limit;
}

static uint8_t record_valid(const uint8_t *image, uint32_t expected_image_crc)
{
    uint32_t magic, payload_len, payload_crc;
    size_t i;
    uint32_t frames, frame_limit, start_point;
    if (s760_s7_crc32(image, S760_S7_SLOT_BYTES) != expected_image_crc) return 0u;
    magic = get32le(image);
    payload_len = get32le(&image[4]);
    payload_crc = get32le(&image[8]);
    if (magic != S760_S7_RECORD_MAGIC || payload_len < 44u ||
        payload_len > S760_S7_SLOT_PAYLOAD_MAX) return 0u;
    if (memcmp(&image[S760_S7_SLOT_HEADER_BYTES], "S7PG", 4u) != 0 ||
        image[16] != 1u || image[17] != 0u) return 0u;
    frames = get32le(&image[24]);
    if (get32le(&image[20]) == 0u || frames == 0u || image[28] > 127u ||
        get32le(&image[52]) != payload_len - 44u ||
        frames > UINT32_MAX / 256u || frames > UINT32_MAX / 2u ||
        frames * 2u != get32le(&image[52])) return 0u;
    frame_limit = frames << 8;
    start_point = get32le(&image[32]);
    if (start_point > frame_limit ||
        !loop_pair_valid(get32le(&image[36]), get32le(&image[40]), frame_limit) ||
        !loop_pair_valid(get32le(&image[44]), get32le(&image[48]), frame_limit)) return 0u;
    if (s760_s7_crc32(&image[S760_S7_SLOT_HEADER_BYTES], payload_len) != payload_crc)
        return 0u;
    for (i = S760_S7_SLOT_HEADER_BYTES + payload_len; i < S760_S7_SLOT_BYTES; ++i)
        if (image[i] != 0xFFu) return 0u;
    return 1u;
}

void s760_s7_abort(s760_s7_context_t *ctx)
{
    if (ctx == NULL) return;
    /* A re-entrant abort must not invalidate the transaction while COMMIT is
     * quiescing, writing, or restoring. Callers must still serialize all API
     * entry points on one owner context; this guard is defense in depth. */
    if (ctx->storage_state != S760_S7_STORAGE_NORMAL &&
        ctx->storage_state != S760_S7_STORAGE_FAULTED) return;
    ctx->active = 0u;
    ctx->received = 0u;
    ctx->session = 0u;
    ctx->last_length = 0u;
}

void s760_s7_init(s760_s7_context_t *ctx, uint8_t *staging,
                  size_t staging_capacity, const s760_s7_ops_t *ops)
{
    if (ctx == NULL) return;
    memset(ctx, 0, sizeof *ctx);
    ctx->staging = staging;
    ctx->staging_capacity = staging_capacity;
    if (ops != NULL) ctx->ops = *ops;
}

int s760_s7_handle(s760_s7_context_t *ctx, const uint8_t *message,
                   size_t message_bytes, uint8_t *reply,
                   size_t reply_capacity, size_t *reply_bytes)
{
    s7_frame_t f;
    uint8_t status = S760_S7_STATUS_OK;
    uint8_t reply_command = S760_S7_CMD_ACK;
    if (reply_bytes != NULL) *reply_bytes = 0u;
    if (ctx == NULL || reply == NULL || reply_bytes == NULL) return -1;
    if (!parse_frame(message, message_bytes, &f)) return 0;
    if (f.version != S760_S7_VERSION) status = S760_S7_ERR_VERSION;
    else if (f.command == S760_S7_CMD_HELLO) {
        if (f.raw_length != 0u) status = S760_S7_ERR_LENGTH;
    } else if (f.command == S760_S7_CMD_BEGIN) {
        if (ctx->storage_state == S760_S7_STORAGE_FAULTED) status = S760_S7_ERR_RESTORE;
        else if (f.slot >= S760_S7_SLOT_COUNT) status = S760_S7_ERR_SLOT;
        else if (f.session == 0u || f.offset != 0u || f.raw_length != 6u ||
                 get16le(f.payload) != S760_S7_SLOT_BYTES)
            status = S760_S7_ERR_LENGTH;
        else if (f.sequence > S760_S7_MAX_BEGIN_SEQUENCE)
            status = S760_S7_ERR_SEQUENCE;
        else if (ctx->active && f.session == ctx->session && f.slot == ctx->slot &&
                 f.sequence == ctx->begin_sequence &&
                 get32le(&f.payload[2]) == ctx->expected_crc32) {
            status = S760_S7_STATUS_DUPLICATE;
        } else if (ctx->active) status = S760_S7_ERR_BUSY;
        else if (ctx->staging == NULL || ctx->staging_capacity < S760_S7_SLOT_BYTES)
            status = S760_S7_ERR_LENGTH;
        else {
            ctx->session = f.session; ctx->slot = f.slot;
            ctx->expected_crc32 = get32le(&f.payload[2]);
            ctx->begin_sequence = f.sequence;
            ctx->received = 0u; ctx->next_sequence = (uint16_t)(f.sequence + 1u);
            ctx->last_length = 0u; ctx->active = 1u;
            memset(ctx->staging, 0xFF, S760_S7_SLOT_BYTES);
        }
    } else if (f.command == S760_S7_CMD_DATA) {
        if (!ctx->active || f.session != ctx->session) status = S760_S7_ERR_SESSION;
        else if (f.slot != ctx->slot) status = S760_S7_ERR_SLOT;
        else if (f.raw_length == 0u || f.raw_length > S760_S7_DATA_MAX)
            status = S760_S7_ERR_LENGTH;
        else if (f.offset > S760_S7_SLOT_BYTES ||
                 (uint32_t)f.raw_length > S760_S7_SLOT_BYTES - f.offset)
            status = S760_S7_ERR_OFFSET;
        else if (f.sequence == ctx->last_sequence && f.offset == ctx->last_offset &&
                 f.raw_length == ctx->last_length &&
                 memcmp(&ctx->staging[f.offset], f.payload, f.raw_length) == 0) {
            status = S760_S7_STATUS_DUPLICATE;
        } else if (f.sequence != ctx->next_sequence) status = S760_S7_ERR_SEQUENCE;
        else if (f.offset != ctx->received ||
                 (uint32_t)f.raw_length > S760_S7_SLOT_BYTES - ctx->received)
            status = S760_S7_ERR_OFFSET;
        else {
            memcpy(&ctx->staging[ctx->received], f.payload, f.raw_length);
            ctx->last_offset = f.offset; ctx->last_length = f.raw_length;
            ctx->last_sequence = f.sequence;
            ctx->received += f.raw_length;
            ctx->next_sequence = (uint16_t)(ctx->next_sequence + 1u);
        }
    } else if (f.command == S760_S7_CMD_COMMIT) {
        if (!ctx->active && ctx->completed && f.session == ctx->completed_session &&
            f.slot == ctx->completed_slot && f.sequence == ctx->completed_sequence &&
            f.offset == S760_S7_SLOT_BYTES && f.raw_length == 0u) {
            status = S760_S7_STATUS_DUPLICATE;
        } else if (!ctx->active || f.session != ctx->session) status = S760_S7_ERR_SESSION;
        else if (f.slot != ctx->slot) status = S760_S7_ERR_SLOT;
        else if (f.raw_length != 0u || f.sequence != ctx->next_sequence ||
                 f.offset != S760_S7_SLOT_BYTES || ctx->received != S760_S7_SLOT_BYTES)
            status = S760_S7_ERR_LENGTH;
        else if (!record_valid(ctx->staging, ctx->expected_crc32)) status = S760_S7_ERR_RECORD;
        else if (ctx->storage_state == S760_S7_STORAGE_FAULTED) status = S760_S7_ERR_RESTORE;
        else if (ctx->ops.storage_quiesce == NULL || ctx->ops.storage_restore == NULL)
            status = S760_S7_ERR_QUIESCE;
        else {
            int q, wrote = 0, restored;
            ctx->storage_state = S760_S7_STORAGE_QUIESCE_REQUESTED;
            q = ctx->ops.storage_quiesce(ctx->ops.user, S760_S7_QUIESCE_TIMEOUT_MS);
            if (q == 0) {
                ctx->storage_state = S760_S7_STORAGE_NORMAL;
                status = S760_S7_ERR_NOT_SILENT;
            } else {
                if (q == 1) {
                    ctx->storage_state = S760_S7_STORAGE_QUIESCED;
                    ctx->storage_state = S760_S7_STORAGE_ACTIVE;
                    if (ctx->ops.write_slot != NULL)
                        wrote = ctx->ops.write_slot(ctx->ops.user, ctx->slot, ctx->staging,
                                                    S760_S7_SLOT_BYTES, ctx->expected_crc32);
                }
                ctx->storage_state = S760_S7_STORAGE_RESTORE;
                restored = ctx->ops.storage_restore(ctx->ops.user);
                if (restored != 1) {
                    ctx->storage_state = S760_S7_STORAGE_FAULTED;
                    status = S760_S7_ERR_RESTORE;
                } else {
                    ctx->storage_state = S760_S7_STORAGE_NORMAL;
                    if (q != 1) status = S760_S7_ERR_QUIESCE;
                    else if (!wrote) status = S760_S7_ERR_FLASH;
                    else {
                        ctx->active = 0u;
                        ctx->completed = 1u;
                        ctx->completed_session = ctx->session;
                        ctx->completed_slot = ctx->slot;
                        ctx->completed_sequence = f.sequence;
                    }
                }
            }
            if (status >= S760_S7_ERR_FRAME && status != S760_S7_ERR_NOT_SILENT)
                s760_s7_abort(ctx);
        }
    } else if (f.command == S760_S7_CMD_ABORT) {
        if (ctx->storage_state == S760_S7_STORAGE_FAULTED)
            status = S760_S7_ERR_RESTORE;
        else if (!ctx->active || f.session != ctx->session)
            status = S760_S7_ERR_SESSION;
        else if (f.slot != ctx->slot)
            status = S760_S7_ERR_SLOT;
        else if (f.raw_length != 0u)
            status = S760_S7_ERR_LENGTH;
        else if (f.offset != 0u)
            status = S760_S7_ERR_OFFSET;
        else if (f.sequence < ctx->begin_sequence || f.sequence > ctx->next_sequence)
            status = S760_S7_ERR_SEQUENCE;
        else s760_s7_abort(ctx);
    } else status = S760_S7_ERR_COMMAND;

    if (status >= S760_S7_ERR_FRAME) reply_command = S760_S7_CMD_NAK;
    *reply_bytes = make_reply(&f, reply_command, status, ctx->received,
                              reply, reply_capacity);
    return *reply_bytes == 0u ? -1 : 1;
}
