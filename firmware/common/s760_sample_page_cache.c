#include "s760_sample_page_cache.h"

#ifdef S760_PAGE_CACHE_TEST_HOOK
extern void s760_page_cache_test_after_copy(s760_page_cache_t *cache, uint8_t slot_index);
#endif

#ifdef S760_PAGE_CACHE_FM1_TARGET
#include "s760_page_cache_irq.h"
#define CACHE_MAIN_LOCK() s760_page_cache_irq_lock()
#define CACHE_MAIN_UNLOCK() s760_page_cache_irq_unlock()
#else
#define CACHE_MAIN_LOCK() ((void)0)
#define CACHE_MAIN_UNLOCK() ((void)0)
#endif

static void cache_publish_barrier(void)
{
#if defined(__GNUC__) || defined(__clang__)
    __asm__ volatile("" ::: "memory");
#endif
}

static uint32_t page_crc32(const void *data, size_t length)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = UINT32_C(0xFFFFFFFF);
    size_t i;
    unsigned bit;
    for (i = 0u; i < length; ++i) {
        crc ^= p[i];
        for (bit = 0u; bit < 8u; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xEDB88320) : 0u);
    }
    return crc ^ UINT32_C(0xFFFFFFFF);
}

static void zero_bytes(void *destination, size_t length)
{
    uint8_t *p = (uint8_t *)destination;
    size_t i;
    for (i = 0u; i < length; ++i) p[i] = 0u;
}

static void copy_bytes(void *destination, const void *source, size_t length)
{
    uint8_t *d = (uint8_t *)destination;
    const uint8_t *s = (const uint8_t *)source;
    size_t i;
    for (i = 0u; i < length; ++i) d[i] = s[i];
}

static void clear_slot(s760_page_cache_slot_t *slot)
{
    /* Caller serializes against the audio ISR. Payload bytes need not be
     * cleared: EMPTY makes them unreachable, and a later load overwrites
     * exactly expected_bytes before READY publication. */
    slot->state = S760_PAGE_CACHE_EMPTY;
    cache_publish_barrier();
    slot->generation = 0u;
    slot->sample_id = 0u;
    slot->page_index = 0u;
    slot->load_token = 0u;
    slot->expected_bytes = 0u;
    slot->expected_crc32 = 0u;
    slot->pin_count = 0u;
    slot->actual_bytes = 0u;
}

static uint32_t next_token(s760_page_cache_t *cache)
{
    uint32_t candidate;
    unsigned i;
    do {
        ++cache->next_load_token;
        if (cache->next_load_token == 0u) ++cache->next_load_token;
        candidate = cache->next_load_token;
        for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i) {
            if (cache->slots[i].state != S760_PAGE_CACHE_EMPTY &&
                cache->slots[i].load_token == candidate)
                break;
        }
    } while (i != S760_PAGE_CACHE_SLOT_COUNT);
    return candidate;
}

void s760_page_cache_init(s760_page_cache_t *cache, uint32_t generation)
{
    unsigned i;
    if (cache == NULL) return;
    zero_bytes(cache, sizeof *cache);
    cache->active_generation = generation == 0u ? 1u : generation;
    cache->next_load_token = 0u;
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i)
        cache->slots[i].state = S760_PAGE_CACHE_EMPTY;
}

s760_page_cache_result_t s760_page_cache_reserve(
    s760_page_cache_t *cache, uint32_t generation, uint32_t sample_id,
    uint32_t page_index, uint32_t expected_bytes, uint32_t expected_crc32,
    uint8_t *slot_index, uint32_t *load_token, int *created)
{
    unsigned i;
    if (cache == NULL || slot_index == NULL || load_token == NULL ||
        created == NULL || generation == 0u || sample_id == 0u ||
        expected_bytes == 0u || expected_bytes > S760_PAGE_CACHE_PAYLOAD_BYTES)
        return S760_PAGE_CACHE_ERR_ARGUMENT;
    CACHE_MAIN_LOCK();
    if (generation != cache->active_generation) {
        CACHE_MAIN_UNLOCK();
        return S760_PAGE_CACHE_ERR_STALE;
    }

    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i) {
        s760_page_cache_slot_t *slot = &cache->slots[i];
        if (slot->state != S760_PAGE_CACHE_EMPTY &&
            slot->generation == generation && slot->sample_id == sample_id &&
            slot->page_index == page_index) {
            if (slot->expected_bytes != expected_bytes ||
                slot->expected_crc32 != expected_crc32) {
                CACHE_MAIN_UNLOCK();
                return S760_PAGE_CACHE_ERR_STATE;
            }
            if (slot->state == S760_PAGE_CACHE_FAILED) {
                slot->load_token = next_token(cache);
                slot->pin_count = 0u;
                slot->actual_bytes = 0u;
                cache_publish_barrier();
                slot->state = S760_PAGE_CACHE_LOADING;
                *created = 1;
            } else {
                *created = 0;
            }
            *slot_index = (uint8_t)i;
            *load_token = slot->load_token;
            CACHE_MAIN_UNLOCK();
            return S760_PAGE_CACHE_OK;
        }
    }

    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i) {
        s760_page_cache_slot_t *slot = &cache->slots[i];
        /* FAILED markers carry no payload or pins and are reclaimable by
         * an unrelated request; this is not READY-page eviction. */
        if (slot->state == S760_PAGE_CACHE_EMPTY ||
            slot->state == S760_PAGE_CACHE_FAILED) {
            slot->generation = generation;
            slot->sample_id = sample_id;
            slot->page_index = page_index;
            slot->load_token = next_token(cache);
            slot->expected_bytes = expected_bytes;
            slot->expected_crc32 = expected_crc32;
            slot->pin_count = 0u;
            slot->actual_bytes = 0u;
            cache_publish_barrier();
            slot->state = S760_PAGE_CACHE_LOADING;
            *slot_index = (uint8_t)i;
            *load_token = slot->load_token;
            *created = 1;
            CACHE_MAIN_UNLOCK();
            return S760_PAGE_CACHE_OK;
        }
    }
    CACHE_MAIN_UNLOCK();
    return S760_PAGE_CACHE_ERR_FULL;
}

s760_page_cache_result_t s760_page_cache_complete(
    s760_page_cache_t *cache, uint8_t slot_index, uint32_t generation,
    uint32_t load_token, const void *payload, size_t payload_bytes)
{
    s760_page_cache_slot_t *slot;
    if (cache == NULL || slot_index >= S760_PAGE_CACHE_SLOT_COUNT ||
        payload == NULL || load_token == 0u || generation == 0u)
        return S760_PAGE_CACHE_ERR_ARGUMENT;
    slot = &cache->slots[slot_index];
    if (slot->state != S760_PAGE_CACHE_LOADING ||
        slot->generation != generation || slot->load_token != load_token ||
        generation != cache->active_generation)
        return S760_PAGE_CACHE_ERR_STALE;
    if (payload_bytes != (size_t)slot->expected_bytes) {
        CACHE_MAIN_LOCK();
        if (slot->state == S760_PAGE_CACHE_LOADING &&
            slot->generation == generation && slot->load_token == load_token)
            clear_slot(slot);
        CACHE_MAIN_UNLOCK();
        return S760_PAGE_CACHE_ERR_LENGTH;
    }
    if (page_crc32(payload, payload_bytes) != slot->expected_crc32) {
        CACHE_MAIN_LOCK();
        if (slot->state == S760_PAGE_CACHE_LOADING &&
            slot->generation == generation && slot->load_token == load_token)
            clear_slot(slot);
        CACHE_MAIN_UNLOCK();
        return S760_PAGE_CACHE_ERR_CRC;
    }

    /* LOADING is not visible to pin(); only the main loop mutates a LOADING
     * slot. Copy and CRC stay outside the interrupt-masked critical section. */
    copy_bytes(slot->payload, payload, payload_bytes);
    cache_publish_barrier();
#ifdef S760_PAGE_CACHE_TEST_HOOK
    /* Test-only deterministic ISR probe; absent from production builds. */
    s760_page_cache_test_after_copy(cache, slot_index);
#endif
    CACHE_MAIN_LOCK();
    if (slot->state != S760_PAGE_CACHE_LOADING ||
        slot->generation != generation || slot->load_token != load_token ||
        generation != cache->active_generation) {
        CACHE_MAIN_UNLOCK();
        return S760_PAGE_CACHE_ERR_STALE;
    }
    slot->actual_bytes = (uint32_t)payload_bytes;
    cache_publish_barrier();
    slot->state = S760_PAGE_CACHE_READY;
    CACHE_MAIN_UNLOCK();
    return S760_PAGE_CACHE_OK;
}

s760_page_cache_result_t s760_page_cache_fail(
    s760_page_cache_t *cache, uint8_t slot_index, uint32_t generation,
    uint32_t load_token)
{
    s760_page_cache_slot_t *slot;
    if (cache == NULL || slot_index >= S760_PAGE_CACHE_SLOT_COUNT ||
        generation == 0u || load_token == 0u)
        return S760_PAGE_CACHE_ERR_ARGUMENT;
    CACHE_MAIN_LOCK();
    slot = &cache->slots[slot_index];
    if (slot->state != S760_PAGE_CACHE_LOADING ||
        slot->generation != generation || slot->load_token != load_token) {
        CACHE_MAIN_UNLOCK();
        return S760_PAGE_CACHE_ERR_STALE;
    }
    clear_slot(slot);
    CACHE_MAIN_UNLOCK();
    return S760_PAGE_CACHE_OK;
}

s760_page_cache_result_t s760_page_cache_fail_terminal(
    s760_page_cache_t *cache, uint8_t slot_index, uint32_t generation,
    uint32_t load_token)
{
    s760_page_cache_slot_t *slot;
    if (cache == NULL || slot_index >= S760_PAGE_CACHE_SLOT_COUNT ||
        generation == 0u || load_token == 0u)
        return S760_PAGE_CACHE_ERR_ARGUMENT;
    CACHE_MAIN_LOCK();
    slot = &cache->slots[slot_index];
    if (slot->state != S760_PAGE_CACHE_LOADING ||
        slot->generation != generation || slot->load_token != load_token) {
        CACHE_MAIN_UNLOCK();
        return S760_PAGE_CACHE_ERR_STALE;
    }
    slot->actual_bytes = 0u;
    cache_publish_barrier();
    slot->state = S760_PAGE_CACHE_FAILED;
    CACHE_MAIN_UNLOCK();
    return S760_PAGE_CACHE_OK;
}

s760_page_cache_result_t s760_page_cache_pin(
    s760_page_cache_t *cache, uint8_t slot_index,
    s760_page_cache_handle_t *handle)
{
    s760_page_cache_slot_t *slot;
    if (cache == NULL || slot_index >= S760_PAGE_CACHE_SLOT_COUNT ||
        handle == NULL)
        return S760_PAGE_CACHE_ERR_ARGUMENT;
    slot = &cache->slots[slot_index];
    if (slot->state != S760_PAGE_CACHE_READY)
        return S760_PAGE_CACHE_ERR_STATE;
    cache_publish_barrier();
    if (slot->pin_count == UINT32_MAX)
        return S760_PAGE_CACHE_ERR_REFCOUNT;
    ++slot->pin_count;
    handle->slot = slot_index;
    handle->load_token = slot->load_token;
    handle->generation = slot->generation;
    return S760_PAGE_CACHE_OK;
}

s760_page_cache_result_t s760_page_cache_unpin(
    s760_page_cache_t *cache, const s760_page_cache_handle_t *handle)
{
    s760_page_cache_slot_t *slot;
    if (cache == NULL || handle == NULL ||
        handle->slot >= S760_PAGE_CACHE_SLOT_COUNT ||
        handle->load_token == 0u || handle->generation == 0u)
        return S760_PAGE_CACHE_ERR_ARGUMENT;
    slot = &cache->slots[handle->slot];
    if (slot->state != S760_PAGE_CACHE_READY ||
        slot->load_token != handle->load_token ||
        slot->generation != handle->generation)
        return S760_PAGE_CACHE_ERR_STALE;
    if (slot->pin_count == 0u)
        return S760_PAGE_CACHE_ERR_REFCOUNT;
    --slot->pin_count;
    return S760_PAGE_CACHE_OK;
}

s760_page_cache_result_t s760_page_cache_evict(
    s760_page_cache_t *cache, uint8_t slot_index)
{
    s760_page_cache_slot_t *slot;
    if (cache == NULL || slot_index >= S760_PAGE_CACHE_SLOT_COUNT)
        return S760_PAGE_CACHE_ERR_ARGUMENT;
    CACHE_MAIN_LOCK();
    slot = &cache->slots[slot_index];
    if (slot->state == S760_PAGE_CACHE_EMPTY) {
        CACHE_MAIN_UNLOCK();
        return S760_PAGE_CACHE_ERR_STATE;
    }
    if (slot->state == S760_PAGE_CACHE_LOADING || slot->pin_count != 0u) {
        CACHE_MAIN_UNLOCK();
        return S760_PAGE_CACHE_ERR_PINNED;
    }
    clear_slot(slot);
    CACHE_MAIN_UNLOCK();
    return S760_PAGE_CACHE_OK;
}

s760_page_cache_result_t s760_page_cache_activate_generation(
    s760_page_cache_t *cache, uint32_t new_generation)
{
    unsigned i;
    if (cache == NULL || new_generation == 0u)
        return S760_PAGE_CACHE_ERR_ARGUMENT;
    CACHE_MAIN_LOCK();
    if (new_generation == cache->active_generation) {
        CACHE_MAIN_UNLOCK();
        return S760_PAGE_CACHE_OK;
    }
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i) {
        const s760_page_cache_slot_t *slot = &cache->slots[i];
        if (slot->state != S760_PAGE_CACHE_EMPTY &&
            slot->generation == cache->active_generation &&
            (slot->state == S760_PAGE_CACHE_LOADING || slot->pin_count != 0u)) {
            CACHE_MAIN_UNLOCK();
            return S760_PAGE_CACHE_ERR_BUSY;
        }
    }
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i) {
        s760_page_cache_slot_t *slot = &cache->slots[i];
        if (slot->state != S760_PAGE_CACHE_EMPTY &&
            slot->generation == cache->active_generation)
            clear_slot(slot);
    }
    cache->active_generation = new_generation;
    CACHE_MAIN_UNLOCK();
    return S760_PAGE_CACHE_OK;
}
