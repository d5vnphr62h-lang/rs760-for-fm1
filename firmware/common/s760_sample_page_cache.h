#ifndef S760_SAMPLE_PAGE_CACHE_H
#define S760_SAMPLE_PAGE_CACHE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S760_PAGE_CACHE_SLOT_COUNT 8u
#define S760_PAGE_CACHE_PAYLOAD_BYTES 1024u
#define S760_PAGE_CACHE_INVALID_SLOT 0xFFu

typedef enum {
    S760_PAGE_CACHE_EMPTY = 0u,
    S760_PAGE_CACHE_LOADING = 1u,
    S760_PAGE_CACHE_READY = 2u,
    S760_PAGE_CACHE_FAILED = 3u
} s760_page_cache_state_t;

typedef enum {
    S760_PAGE_CACHE_OK = 0,
    S760_PAGE_CACHE_ERR_ARGUMENT = -1,
    S760_PAGE_CACHE_ERR_FULL = -2,
    S760_PAGE_CACHE_ERR_STATE = -3,
    S760_PAGE_CACHE_ERR_STALE = -4,
    S760_PAGE_CACHE_ERR_LENGTH = -5,
    S760_PAGE_CACHE_ERR_CRC = -6,
    S760_PAGE_CACHE_ERR_PINNED = -7,
    S760_PAGE_CACHE_ERR_BUSY = -8,
    S760_PAGE_CACHE_ERR_REFCOUNT = -9
} s760_page_cache_result_t;

typedef struct {
    uint8_t slot;
    uint32_t load_token;
    uint32_t generation;
} s760_page_cache_handle_t;

typedef struct {
    volatile uint8_t state;
    uint8_t reserved[3];
    uint32_t generation;
    uint32_t sample_id;
    uint32_t page_index;
    uint32_t load_token;
    uint32_t expected_bytes;
    uint32_t expected_crc32;
    volatile uint32_t pin_count;
    uint32_t actual_bytes;
    uint8_t payload[S760_PAGE_CACHE_PAYLOAD_BYTES];
} s760_page_cache_slot_t;

typedef struct {
    uint32_t next_load_token;
    uint32_t active_generation;
    s760_page_cache_slot_t slots[S760_PAGE_CACHE_SLOT_COUNT];
} s760_page_cache_t;

/* Target call-context contract:
 * - Call init before enabling audio interrupts or allowing pin/unpin.
 * - reserve/complete/fail/evict/activate are main-loop only; pin/unpin are
 *   audio-ISR only. These APIs are not reentrant.
 * - Main-loop APIs require interrupts to be enabled on entry and must not be
 *   called from an already-masked/nested critical section: the pinned HAL's
 *   fm1_irq_on() unconditionally enables interrupts on exit.
 * - complete() requires payload to remain stable and not overlap the cache
 *   slot payload for the duration of the call.
 * - Target builds mask interrupts around bounded metadata transitions. Host
 *   builds use no-op locks and remain single-threaded. */
void s760_page_cache_init(s760_page_cache_t *cache, uint32_t generation);

/* Reserves a matching page or coalesces with an existing LOADING/READY key.
 * Returns slot index; created is 1 only for a new LOADING reservation. */
s760_page_cache_result_t s760_page_cache_reserve(
    s760_page_cache_t *cache, uint32_t generation, uint32_t sample_id,
    uint32_t page_index, uint32_t expected_bytes, uint32_t expected_crc32,
    uint8_t *slot_index, uint32_t *load_token, int *created);

/* Completion validates token, generation, exact length, and CRC before READY. */
s760_page_cache_result_t s760_page_cache_complete(
    s760_page_cache_t *cache, uint8_t slot_index, uint32_t generation,
    uint32_t load_token, const void *payload, size_t payload_bytes);

s760_page_cache_result_t s760_page_cache_fail(
    s760_page_cache_t *cache, uint8_t slot_index, uint32_t generation,
    uint32_t load_token);

/* Retains the page key as a terminal failure marker until a fresh request
 * reserves it again or the generation is retired. */
s760_page_cache_result_t s760_page_cache_fail_terminal(
    s760_page_cache_t *cache, uint8_t slot_index, uint32_t generation,
    uint32_t load_token);

s760_page_cache_result_t s760_page_cache_pin(
    s760_page_cache_t *cache, uint8_t slot_index,
    s760_page_cache_handle_t *handle);

s760_page_cache_result_t s760_page_cache_unpin(
    s760_page_cache_t *cache, const s760_page_cache_handle_t *handle);

s760_page_cache_result_t s760_page_cache_evict(
    s760_page_cache_t *cache, uint8_t slot_index);

/* Switches active generation only if no old-generation load or pin remains.
 * Unpinned old READY slots are invalidated during the switch. */
s760_page_cache_result_t s760_page_cache_activate_generation(
    s760_page_cache_t *cache, uint32_t new_generation);

#ifdef __cplusplus
}
#endif
#endif
