#include "../firmware/common/s760_sample_page_cache.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static unsigned lock_calls, unlock_calls, irq_depth, pending_isr, isr_calls, arm_isr;
static s760_page_cache_t *isr_cache;
static uint8_t isr_slot;
static s760_page_cache_handle_t isr_handle;
static s760_page_cache_result_t isr_result;

void fm1_irq_off(void)
{
    assert(irq_depth == 0u);
    ++lock_calls;
    irq_depth = 1u;
    if (arm_isr) pending_isr = 1u; /* ALNK0 becomes pending while CLI is active. */
}

void fm1_irq_on(void)
{
    assert(irq_depth == 1u);
    ++unlock_calls;
    irq_depth = 0u; /* CSYNC; STI: delivery is restored before dispatch. */
    if (pending_isr) {
        pending_isr = 0u;
        arm_isr = 0u;
        ++isr_calls;
        isr_result = s760_page_cache_pin(isr_cache, isr_slot, &isr_handle);
    }
}

static uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t crc = UINT32_C(0xFFFFFFFF);
    size_t i;
    unsigned b;
    for (i = 0u; i < n; ++i) {
        crc ^= p[i];
        for (b = 0u; b < 8u; ++b)
            crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xEDB88320) : 0u);
    }
    return crc ^ UINT32_C(0xFFFFFFFF);
}

static uint8_t make_ready(s760_page_cache_t *cache, uint32_t generation,
                          uint32_t sample_id, const uint8_t *payload, size_t bytes)
{
    uint8_t slot;
    uint32_t token;
    int created;
    assert(s760_page_cache_reserve(cache, generation, sample_id, 0u,
           (uint32_t)bytes, crc32(payload, bytes), &slot, &token, &created)
           == S760_PAGE_CACHE_OK);
    assert(created == 1);
    assert(s760_page_cache_complete(cache, slot, generation, token,
           payload, bytes) == S760_PAGE_CACHE_OK);
    return slot;
}

static void arm_pending_pin(s760_page_cache_t *cache, uint8_t slot)
{
    isr_cache = cache;
    isr_slot = slot;
    isr_result = S760_PAGE_CACHE_ERR_ARGUMENT;
    pending_isr = 0u;
    arm_isr = 1u;
}

int main(void)
{
    s760_page_cache_t cache;
    const uint8_t payload[4] = {0x10u, 0x20u, 0x30u, 0x40u};
    s760_page_cache_handle_t before_handle;
    uint8_t slot;

    s760_page_cache_init(&cache, 1u);

    /* A pin immediately before eviction wins; eviction must refuse. */
    slot = make_ready(&cache, 1u, 7u, payload, sizeof payload);
    assert(s760_page_cache_pin(&cache, slot, &before_handle) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_evict(&cache, slot) == S760_PAGE_CACHE_ERR_PINNED);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_READY);
    assert(cache.slots[slot].pin_count == 1u);
    assert(s760_page_cache_unpin(&cache, &before_handle) == S760_PAGE_CACHE_OK);

    /* A pin pending during eviction runs only after unlock and sees EMPTY. */
    arm_pending_pin(&cache, slot);
    assert(s760_page_cache_evict(&cache, slot) == S760_PAGE_CACHE_OK);
    assert(isr_calls == 1u);
    assert(isr_result == S760_PAGE_CACHE_ERR_STATE);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_EMPTY);

    /* Generation activation has the same exclusion/publication property. */
    slot = make_ready(&cache, 1u, 8u, payload, sizeof payload);
    arm_pending_pin(&cache, slot);
    assert(s760_page_cache_activate_generation(&cache, 2u) == S760_PAGE_CACHE_OK);
    assert(isr_calls == 2u);
    assert(isr_result == S760_PAGE_CACHE_ERR_STATE);
    assert(cache.active_generation == 2u);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_EMPTY);

    assert(irq_depth == 0u);
    assert(pending_isr == 0u);
    assert(lock_calls == unlock_calls);
    assert(lock_calls == 7u);
    puts("S-760 target IRQ deterministic interleaving test: PASS");
    return 0;
}
