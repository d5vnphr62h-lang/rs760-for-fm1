#ifndef S760_S7_SYSEX_H
#define S760_S7_SYSEX_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S760_S7_VERSION 1u
#define S760_S7_SLOT_COUNT 8u
#define S760_S7_SLOT_BYTES 16384u
#define S760_S7_SLOT_HEADER_BYTES 12u
#define S760_S7_SLOT_PAYLOAD_MAX 16372u
#define S760_S7_DATA_MAX 192u
#define S760_S7_FRAME_MAX 256u
#define S760_S7_STORE_MAGIC UINT32_C(0x30363753)
#define S760_S7_SLOT_MAGIC UINT32_C(0x544F4C53)
#define S760_S7_RECORD_MAGIC (S760_S7_STORE_MAGIC ^ S760_S7_SLOT_MAGIC)

enum s760_s7_command {
    S760_S7_CMD_HELLO = 1u,
    S760_S7_CMD_BEGIN = 2u,
    S760_S7_CMD_DATA = 3u,
    S760_S7_CMD_COMMIT = 4u,
    S760_S7_CMD_ABORT = 5u,
    S760_S7_CMD_ACK = 0x70u,
    S760_S7_CMD_NAK = 0x71u
};

enum s760_s7_status {
    S760_S7_STATUS_OK = 0u,
    S760_S7_STATUS_DUPLICATE = 1u,
    S760_S7_ERR_FRAME = 16u,
    S760_S7_ERR_VERSION = 17u,
    S760_S7_ERR_COMMAND = 18u,
    S760_S7_ERR_BUSY = 19u,
    S760_S7_ERR_SESSION = 20u,
    S760_S7_ERR_SLOT = 21u,
    S760_S7_ERR_LENGTH = 22u,
    S760_S7_ERR_OFFSET = 23u,
    S760_S7_ERR_SEQUENCE = 24u,
    S760_S7_ERR_CRC = 25u,
    S760_S7_ERR_RECORD = 26u,
    S760_S7_ERR_NOT_SILENT = 27u,
    S760_S7_ERR_FLASH = 28u
};

typedef int (*s760_s7_is_silent_fn)(void *user);
/* Must map slot 0..7 only to its approved four-sector region, write the full
 * 16 KiB image, and verify readback before returning success. No address is
 * accepted from the wire. */
typedef int (*s760_s7_write_slot_fn)(void *user, uint8_t slot,
                                     const uint8_t *image, size_t image_bytes,
                                     uint32_t image_crc32);

typedef struct {
    s760_s7_is_silent_fn is_silent;
    s760_s7_write_slot_fn write_slot;
    void *user;
} s760_s7_ops_t;

typedef struct {
    s760_s7_ops_t ops;
    uint8_t *staging;
    size_t staging_capacity;
    uint32_t session;
    uint32_t expected_crc32;
    uint32_t received;
    uint32_t last_offset;
    uint16_t last_length;
    uint16_t last_sequence;
    uint16_t next_sequence;
    uint16_t begin_sequence;
    uint16_t completed_sequence;
    uint32_t completed_session;
    uint8_t completed_slot;
    uint8_t completed;
    uint8_t slot;
    uint8_t active;
} s760_s7_context_t;

void s760_s7_init(s760_s7_context_t *ctx, uint8_t *staging,
                  size_t staging_capacity, const s760_s7_ops_t *ops);
/* Discard an in-progress RAM transaction; never touches flash. */
void s760_s7_abort(s760_s7_context_t *ctx);
/* Handles one complete MIDI SysEx message including F0/F7. Returns 1 when a
 * reply was written, 0 for an ignored/empty input, and -1 for no reply space. */
int s760_s7_handle(s760_s7_context_t *ctx, const uint8_t *message,
                   size_t message_bytes, uint8_t *reply,
                   size_t reply_capacity, size_t *reply_bytes);
uint32_t s760_s7_crc32(const uint8_t *data, size_t bytes);
uint16_t s760_s7_crc16(const uint8_t *data, size_t bytes);

#ifdef __cplusplus
}
#endif
#endif
