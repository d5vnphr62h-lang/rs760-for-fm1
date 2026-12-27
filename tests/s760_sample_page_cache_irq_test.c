#include "../firmware/common/s760_sample_page_cache.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static unsigned lock_calls;
static unsigned unlock_calls;
static unsigned irq_depth;

void fm1_irq_off(void)
{
    assert(irq_depth == 0u);
    ++lock_calls;
    irq_depth = 1u;
}

void fm1_irq_on(void)
{
    assert(irq_depth == 1u);
    ++unlock_calls;
    irq_depth = 0u;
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

int main(void)
{
    s760_page_cache_t cache;
    const uint8_t payload[4] = {0x10u, 0x20u, 0x30u, 0x40u};
    uint8_t slot;
    uint32_t token;
    int created;
    s760_page_cache_handle_t handle;
    unsigned locks_before_isr;

    s760_page_cache_init(&cache, 1u);
    assert(s760_page_cache_reserve(&cache, 1u, 7u, 0u, sizeof payload,
           crc32(payload, sizeof payload), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    assert(created == 1);
    assert(s760_page_cache_complete(&cache, slot, 1u, token, payload,
           sizeof payload) == S760_PAGE_CACHE_OK);

    locks_before_isr = lock_calls;
    assert(s760_page_cache_pin(&cache, slot, &handle) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_unpin(&cache, &handle) == S760_PAGE_CACHE_OK);
    assert(lock_calls == locks_before_isr); /* ISR APIs never take main-loop lock. */

    assert(s760_page_cache_evict(&cache, slot) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_reserve(&cache, 1u, 8u, 0u, sizeof payload,
           crc32(payload, sizeof payload), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_fail(&cache, slot, 1u, token) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_activate_generation(&cache, 2u) == S760_PAGE_CACHE_OK);

    assert(irq_depth == 0u);
    assert(lock_calls == unlock_calls);
    /* Exactly six main-loop critical sections are expected in this fixture:
     * reserve, complete publication, evict, reserve, fail, generation switch. */
    assert(lock_calls == 6u);
    puts("S-760 target IRQ lock-balance test: PASS");
    return 0;
}
