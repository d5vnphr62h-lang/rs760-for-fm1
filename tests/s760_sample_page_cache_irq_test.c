#include "../firmware/common/s760_sample_page_cache.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static unsigned lock_calls;
static unsigned unlock_calls;
static unsigned irq_depth;
static s760_page_cache_t *pending_cache;
static uint8_t pending_slot;
static int pending_pin;
static s760_page_cache_result_t pending_result;
static s760_page_cache_handle_t pending_handle;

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
    /* Model a single pending audio ISR becoming runnable immediately after
     * the main-loop critical section re-enables interrupts. */
    if (pending_pin) {
        pending_pin = 0;
        assert(irq_depth == 0u);
        pending_result = s760_page_cache_pin(
            pending_cache, pending_slot, &pending_handle);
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

static const uint8_t payload[4] = {0x10u, 0x20u, 0x30u, 0x40u};

static unsigned after_copy_hook_calls;
static s760_page_cache_result_t after_copy_pin_result;
static s760_page_cache_t *after_copy_cache;
static uint8_t after_copy_slot;
void s760_page_cache_test_after_copy(s760_page_cache_t *cache, uint8_t slot)
{
    s760_page_cache_handle_t handle;
    assert(irq_depth==0u);
    ++after_copy_hook_calls; after_copy_cache=cache; after_copy_slot=slot;
    assert(cache->slots[slot].state==S760_PAGE_CACHE_LOADING);
    assert(cache->slots[slot].actual_bytes==0u);
    assert(cache->slots[slot].payload[0]==payload[0]);
    assert(cache->slots[slot].payload[3]==payload[3]);
    after_copy_pin_result=s760_page_cache_pin(cache,slot,&handle);
}


static void schedule_pin(s760_page_cache_t *cache, uint8_t slot)
{
    assert(!pending_pin);
    pending_cache = cache;
    pending_slot = slot;
    pending_pin = 1;
    pending_result = S760_PAGE_CACHE_ERR_STATE;
}

static uint8_t make_ready(s760_page_cache_t *cache, uint32_t sample_id)
{
    uint8_t slot;
    uint32_t token;
    int created;
    s760_page_cache_init(cache, 1u);
    assert(s760_page_cache_reserve(cache, 1u, sample_id, 0u, sizeof payload,
           crc32(payload, sizeof payload), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    assert(created == 1);
    assert(s760_page_cache_complete(cache, slot, 1u, token, payload,
           sizeof payload) == S760_PAGE_CACHE_OK);
    return slot;
}


static void test_pending_pin_during_reserve_sees_loading(void)
{
    s760_page_cache_t cache; uint8_t slot=S760_PAGE_CACHE_INVALID_SLOT;
    uint32_t token=0u; int created=0;
    s760_page_cache_init(&cache,1u); schedule_pin(&cache,0u);
    assert(s760_page_cache_reserve(&cache,1u,12u,0u,sizeof payload,
           crc32(payload,sizeof payload),&slot,&token,&created)==S760_PAGE_CACHE_OK);
    assert(!pending_pin && pending_result==S760_PAGE_CACHE_ERR_STATE);
    assert(created==1 && slot==0u && token!=0u);
    assert(cache.slots[slot].state==S760_PAGE_CACHE_LOADING);
    assert(cache.slots[slot].generation==1u && cache.slots[slot].load_token==token);
    assert(cache.slots[slot].pin_count==0u);
}

static void test_pin_before_evict_blocks_eviction(void)
{
    s760_page_cache_t cache;
    s760_page_cache_handle_t handle;
    uint8_t slot = make_ready(&cache, 7u);
    assert(s760_page_cache_pin(&cache, slot, &handle) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_evict(&cache, slot) == S760_PAGE_CACHE_ERR_PINNED);
    assert(s760_page_cache_unpin(&cache, &handle) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_evict(&cache, slot) == S760_PAGE_CACHE_OK);
}


static void test_pin_during_complete_copy_window_sees_loading(void)
{
    s760_page_cache_t cache; uint8_t slot; uint32_t token; int created;
    s760_page_cache_handle_t handle;
    s760_page_cache_init(&cache,1u);
    assert(s760_page_cache_reserve(&cache,1u,13u,0u,sizeof payload,
           crc32(payload,sizeof payload),&slot,&token,&created)==S760_PAGE_CACHE_OK);
    assert(created==1);
    after_copy_hook_calls=0u; after_copy_pin_result=S760_PAGE_CACHE_OK;
    after_copy_cache=NULL; after_copy_slot=S760_PAGE_CACHE_INVALID_SLOT;
    assert(s760_page_cache_complete(&cache,slot,1u,token,payload,sizeof payload)==S760_PAGE_CACHE_OK);
    assert(after_copy_hook_calls==1u && after_copy_cache==&cache && after_copy_slot==slot);
    assert(after_copy_pin_result==S760_PAGE_CACHE_ERR_STATE);
    assert(cache.slots[slot].state==S760_PAGE_CACHE_READY);
    assert(cache.slots[slot].generation==1u && cache.slots[slot].load_token==token);
    assert(cache.slots[slot].actual_bytes==sizeof payload && cache.slots[slot].pin_count==0u);
    assert(cache.slots[slot].payload[0]==payload[0] && cache.slots[slot].payload[3]==payload[3]);
    assert(s760_page_cache_pin(&cache,slot,&handle)==S760_PAGE_CACHE_OK);
    assert(cache.slots[slot].pin_count==1u);
    assert(s760_page_cache_unpin(&cache,&handle)==S760_PAGE_CACHE_OK);
    assert(cache.slots[slot].pin_count==0u);
}

static void test_pending_pin_after_evict_cannot_pin_cleared_slot(void)
{
    s760_page_cache_t cache;
    uint8_t slot = make_ready(&cache, 8u);
    schedule_pin(&cache, slot);
    assert(s760_page_cache_evict(&cache, slot) == S760_PAGE_CACHE_OK);
    assert(!pending_pin);
    assert(pending_result == S760_PAGE_CACHE_ERR_STATE);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_EMPTY);
}

static void test_pending_pin_after_generation_switch_sees_empty_slot(void)
{
    s760_page_cache_t cache;
    uint8_t slot = make_ready(&cache, 9u);
    schedule_pin(&cache, slot);
    assert(s760_page_cache_activate_generation(&cache, 2u) == S760_PAGE_CACHE_OK);
    assert(!pending_pin);
    assert(pending_result == S760_PAGE_CACHE_ERR_STATE);
    assert(cache.active_generation == 2u);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_EMPTY);
}

static void test_pin_after_ready_publication_sees_complete_payload(void)
{
    s760_page_cache_t cache;
    uint8_t slot;
    uint32_t token;
    int created;
    s760_page_cache_init(&cache, 1u);
    assert(s760_page_cache_reserve(&cache, 1u, 10u, 0u, sizeof payload,
           crc32(payload, sizeof payload), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    assert(created == 1);
    schedule_pin(&cache, slot);
    assert(s760_page_cache_complete(&cache, slot, 1u, token, payload,
           sizeof payload) == S760_PAGE_CACHE_OK);
    assert(!pending_pin);
    assert(pending_result == S760_PAGE_CACHE_OK);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_READY);
    assert(cache.slots[slot].pin_count == 1u);
    assert(cache.slots[slot].actual_bytes == sizeof payload);
    assert(cache.slots[slot].payload[0] == payload[0]);
    assert(cache.slots[slot].payload[3] == payload[3]);
    assert(s760_page_cache_unpin(&cache, &pending_handle) == S760_PAGE_CACHE_OK);
}

static void test_existing_pin_blocks_generation_switch(void)
{
    s760_page_cache_t cache;
    s760_page_cache_handle_t handle;
    uint8_t slot = make_ready(&cache, 11u);
    assert(s760_page_cache_pin(&cache, slot, &handle) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_activate_generation(&cache, 2u) == S760_PAGE_CACHE_ERR_BUSY);
    assert(cache.active_generation == 1u);
    assert(s760_page_cache_unpin(&cache, &handle) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_activate_generation(&cache, 2u) == S760_PAGE_CACHE_OK);
    assert(cache.active_generation == 2u);
}

int main(void)
{
    test_pending_pin_during_reserve_sees_loading();
    test_pin_during_complete_copy_window_sees_loading();
    test_pin_before_evict_blocks_eviction();
    test_pending_pin_after_evict_cannot_pin_cleared_slot();
    test_pending_pin_after_generation_switch_sees_empty_slot();
    test_pin_after_ready_publication_sees_complete_payload();
    test_existing_pin_blocks_generation_switch();

    assert(!pending_pin);
    assert(irq_depth == 0u);
    assert(lock_calls == unlock_calls);
    puts("S-760 target IRQ cache interleaving tests: PASS");
    return 0;
}
