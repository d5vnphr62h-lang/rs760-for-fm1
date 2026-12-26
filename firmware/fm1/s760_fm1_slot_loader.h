#ifndef S760_FM1_SLOT_LOADER_H
#define S760_FM1_SLOT_LOADER_H

#include <stdint.h>
#include "../common/s760_sample_page.h"

/*
 * Include only after the pinned Dinghy platform.c in the same translation
 * unit. This adapter obtains the payload length from the 12-byte outer record,
 * then delegates the full record/CRC check and payload read to slot_load().
 *
 * The caller must stage only while audio DMA is stopped: Dinghy st_read()
 * masks interrupts for each 256-byte flash-read batch. This function performs
 * no erase/program operation and never changes flash.
 */
static int s760_fm1_slot_load_payload(void *context, uint16_t slot,
                                      uint8_t *destination,
                                      uint32_t capacity,
                                      uint32_t *payload_length)
{
    uint32_t header[3];
    uint32_t offset;
    (void)context;
    if (slot >= NSLOT || destination == 0 || payload_length == 0)
        return -1;
    offset = SLOTS_AT + (uint32_t)slot * SLOT_SECT * 0x1000u;
    if (st_read(offset, header, (uint32_t)sizeof header) != 0)
        return -1;
    if (header[0] != (SLOT_MAGIC ^ STORE_MAGIC) ||
        header[1] < S760_SAMPLE_PAGE_HEADER_BYTES ||
        header[1] > SLOT_MAX ||
        header[1] > S760_SAMPLE_PAGE_MAX_PAYLOAD_BYTES ||
        header[1] > capacity)
        return -1;
    if (slot_load(slot, destination, header[1]) != 0)
        return -1;
    *payload_length = header[1];
    return 0;
}

#endif
