#include "../firmware/common/s760_sample_page_cache.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t crc32(const void *data, size_t length)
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

static void test_load_publish_and_coalesce(void)
{
    s760_page_cache_t cache;
    uint8_t payload[4] = {0u, 1u, 2u, 3u};
    uint8_t slot, same_slot;
    uint32_t token, same_token;
    int created, same_created;
    s760_page_cache_handle_t handle;

    s760_page_cache_init(&cache, 7u);
    assert(s760_page_cache_reserve(&cache, 7u, 99u, 0u, sizeof payload,
           crc32(payload, sizeof payload), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    assert(created == 1 && cache.slots[slot].state == S760_PAGE_CACHE_LOADING);
    assert(s760_page_cache_reserve(&cache, 7u, 99u, 0u, sizeof payload,
           crc32(payload, sizeof payload), &same_slot, &same_token,
           &same_created) == S760_PAGE_CACHE_OK);
    assert(same_created == 0 && same_slot == slot && same_token == token);
    assert(s760_page_cache_pin(&cache, slot, &handle) == S760_PAGE_CACHE_ERR_STATE);
    assert(s760_page_cache_complete(&cache, slot, 7u, token, payload,
           sizeof payload) == S760_PAGE_CACHE_OK);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_READY);
    assert(cache.slots[slot].actual_bytes == sizeof payload);
    assert(memcmp(cache.slots[slot].payload, payload, sizeof payload) == 0);
    assert(s760_page_cache_reserve(&cache, 7u, 99u, 0u, sizeof payload,
           crc32(payload, sizeof payload), &same_slot, &same_token,
           &same_created) == S760_PAGE_CACHE_OK);
    assert(same_created == 0 && same_slot == slot);
    assert(s760_page_cache_pin(&cache, slot, &handle) == S760_PAGE_CACHE_OK);
    assert(cache.slots[slot].pin_count == 1u);
    assert(s760_page_cache_evict(&cache, slot) == S760_PAGE_CACHE_ERR_PINNED);
    assert(s760_page_cache_unpin(&cache, &handle) == S760_PAGE_CACHE_OK);
    assert(cache.slots[slot].pin_count == 0u);
    assert(s760_page_cache_evict(&cache, slot) == S760_PAGE_CACHE_OK);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_EMPTY);
}

static void test_bad_length_crc_and_failure(void)
{
    s760_page_cache_t cache;
    uint8_t payload[4] = {8u, 7u, 6u, 5u};
    uint8_t slot;
    uint32_t token;
    int created;

    s760_page_cache_init(&cache, 1u);
    assert(s760_page_cache_reserve(&cache, 1u, 1u, 0u, 4u,
           crc32(payload, 4u), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_complete(&cache, slot, 1u, token, payload, 3u) ==
           S760_PAGE_CACHE_ERR_LENGTH);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_EMPTY);

    assert(s760_page_cache_reserve(&cache, 1u, 1u, 0u, 4u,
           crc32(payload, 4u), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    payload[0] ^= 0xFFu;
    assert(s760_page_cache_complete(&cache, slot, 1u, token, payload, 4u) ==
           S760_PAGE_CACHE_ERR_CRC);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_EMPTY);

    assert(s760_page_cache_reserve(&cache, 1u, 1u, 0u, 4u,
           crc32(payload, 4u), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_fail(&cache, slot, 1u, token) == S760_PAGE_CACHE_OK);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_EMPTY);
    assert(s760_page_cache_fail(&cache, slot, 1u, token) == S760_PAGE_CACHE_ERR_STALE);
}

static void test_stale_completion_and_reused_slot(void)
{
    s760_page_cache_t cache;
    uint8_t payload[2] = {1u, 2u};
    uint8_t slot, reused;
    uint32_t old_token, new_token;
    int created;

    s760_page_cache_init(&cache, 4u);
    assert(s760_page_cache_reserve(&cache, 4u, 3u, 0u, 2u,
           crc32(payload, 2u), &slot, &old_token, &created) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_fail(&cache, slot, 4u, old_token) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_reserve(&cache, 4u, 3u, 1u, 2u,
           crc32(payload, 2u), &reused, &new_token, &created) == S760_PAGE_CACHE_OK);
    assert(reused == slot && new_token != old_token);
    assert(s760_page_cache_complete(&cache, slot, 4u, old_token, payload, 2u) ==
           S760_PAGE_CACHE_ERR_STALE);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_LOADING);
    assert(s760_page_cache_complete(&cache, slot, 4u, new_token, payload, 2u) ==
           S760_PAGE_CACHE_OK);
}

static void test_no_evict_loading_and_capacity(void)
{
    s760_page_cache_t cache;
    uint8_t slots[S760_PAGE_CACHE_SLOT_COUNT];
    uint32_t tokens[S760_PAGE_CACHE_SLOT_COUNT];
    uint8_t i;
    int created;

    s760_page_cache_init(&cache, 2u);
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i) {
        assert(s760_page_cache_reserve(&cache, 2u, (uint32_t)i + 1u, 0u, 1u,
               0u, &slots[i], &tokens[i], &created) == S760_PAGE_CACHE_OK);
        assert(created == 1);
        assert(s760_page_cache_evict(&cache, slots[i]) == S760_PAGE_CACHE_ERR_PINNED);
    }
    assert(s760_page_cache_reserve(&cache, 2u, 100u, 0u, 1u, 0u,
           &slots[0], &tokens[0], &created) == S760_PAGE_CACHE_ERR_FULL);
}

static void test_generation_barrier_and_old_handles(void)
{
    s760_page_cache_t cache;
    uint8_t payload[2] = {4u, 5u};
    uint8_t slot, new_slot;
    uint32_t token, new_token;
    int created;
    s760_page_cache_handle_t handle;

    s760_page_cache_init(&cache, 10u);
    assert(s760_page_cache_reserve(&cache, 10u, 5u, 0u, 2u,
           crc32(payload, 2u), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_activate_generation(&cache, 11u) ==
           S760_PAGE_CACHE_ERR_BUSY); /* old load is still outstanding */
    assert(s760_page_cache_complete(&cache, slot, 10u, token, payload, 2u) ==
           S760_PAGE_CACHE_OK);
    assert(s760_page_cache_pin(&cache, slot, &handle) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_activate_generation(&cache, 11u) ==
           S760_PAGE_CACHE_ERR_BUSY); /* old voice retains page */
    assert(s760_page_cache_unpin(&cache, &handle) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_activate_generation(&cache, 11u) == S760_PAGE_CACHE_OK);
    assert(cache.active_generation == 11u);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_EMPTY);
    assert(s760_page_cache_reserve(&cache, 10u, 5u, 0u, 2u,
           crc32(payload, 2u), &new_slot, &new_token, &created) ==
           S760_PAGE_CACHE_ERR_STALE);
    assert(s760_page_cache_reserve(&cache, 11u, 5u, 0u, 2u,
           crc32(payload, 2u), &new_slot, &new_token, &created) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_complete(&cache, new_slot, 10u, token, payload, 2u) ==
           S760_PAGE_CACHE_ERR_STALE);
}

static void test_unpin_handle_validation(void)
{
    s760_page_cache_t cache;
    uint8_t payload[1] = {0xAAu};
    uint8_t slot;
    uint32_t token;
    int created;
    s760_page_cache_handle_t handle, stale;

    s760_page_cache_init(&cache, 3u);
    assert(s760_page_cache_reserve(&cache, 3u, 8u, 0u, 1u,
           crc32(payload, 1u), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_complete(&cache, slot, 3u, token, payload, 1u) ==
           S760_PAGE_CACHE_OK);
    assert(s760_page_cache_pin(&cache, slot, &handle) == S760_PAGE_CACHE_OK);
    stale = handle;
    stale.generation++;
    assert(s760_page_cache_unpin(&cache, &stale) == S760_PAGE_CACHE_ERR_STALE);
    assert(s760_page_cache_unpin(&cache, &handle) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_unpin(&cache, &handle) == S760_PAGE_CACHE_ERR_REFCOUNT);
}


static void test_pin_count_overflow(void)
{
    s760_page_cache_t cache;
    uint8_t payload[1] = {0x3Cu};
    uint8_t slot;
    uint32_t token;
    int created;
    s760_page_cache_handle_t handle;

    s760_page_cache_init(&cache, 9u);
    assert(s760_page_cache_reserve(&cache, 9u, 4u, 0u, 1u,
           crc32(payload, 1u), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    assert(s760_page_cache_complete(&cache, slot, 9u, token, payload, 1u) ==
           S760_PAGE_CACHE_OK);
    cache.slots[slot].pin_count = UINT32_MAX;
    assert(s760_page_cache_pin(&cache, slot, &handle) == S760_PAGE_CACHE_ERR_REFCOUNT);
    assert(cache.slots[slot].pin_count == UINT32_MAX);
}


static void test_stale_unpin_after_same_slot_recycling(void)
{
    s760_page_cache_t cache;
    uint8_t a[2] = {0xA1u, 0xA2u}, b[2] = {0xB1u, 0xB2u};
    uint8_t sa, sb; uint32_t ta, tb; int created;
    s760_page_cache_handle_t old_handle, new_handle;
    s760_page_cache_init(&cache, 12u);
    assert(s760_page_cache_reserve(&cache,12u,21u,0u,2u,crc32(a,2u),&sa,&ta,&created)==S760_PAGE_CACHE_OK);
    assert(created==1);
    assert(s760_page_cache_complete(&cache,sa,12u,ta,a,2u)==S760_PAGE_CACHE_OK);
    assert(s760_page_cache_pin(&cache,sa,&old_handle)==S760_PAGE_CACHE_OK);
    assert(cache.slots[sa].pin_count==1u);
    assert(s760_page_cache_unpin(&cache,&old_handle)==S760_PAGE_CACHE_OK);
    assert(cache.slots[sa].pin_count==0u);
    assert(s760_page_cache_evict(&cache,sa)==S760_PAGE_CACHE_OK);
    assert(s760_page_cache_reserve(&cache,12u,22u,0u,2u,crc32(b,2u),&sb,&tb,&created)==S760_PAGE_CACHE_OK);
    assert(created==1 && sb==sa && tb!=ta);
    assert(s760_page_cache_complete(&cache,sb,12u,tb,b,2u)==S760_PAGE_CACHE_OK);
    assert(s760_page_cache_pin(&cache,sb,&new_handle)==S760_PAGE_CACHE_OK);
    assert(cache.slots[sb].pin_count==1u);
    assert(s760_page_cache_unpin(&cache,&old_handle)==S760_PAGE_CACHE_ERR_STALE);
    assert(cache.slots[sb].state==S760_PAGE_CACHE_READY);
    assert(cache.slots[sb].generation==12u && cache.slots[sb].load_token==tb);
    assert(cache.slots[sb].pin_count==1u);
    assert(s760_page_cache_unpin(&cache,&new_handle)==S760_PAGE_CACHE_OK);
    assert(cache.slots[sb].pin_count==0u);
}

static void test_terminal_failure_can_be_explicitly_retried(void)
{
    s760_page_cache_t cache;
    uint8_t payload[2] = {0x31u, 0x42u};
    uint8_t slot, retry_slot;
    uint32_t token, retry_token;
    int created, retry_created;
    s760_page_cache_init(&cache, 5u);
    assert(s760_page_cache_reserve(&cache, 5u, 77u, 3u, 2u,
        crc32(payload, 2u), &slot, &token, &created) == S760_PAGE_CACHE_OK);
    assert(created == 1);
    assert(s760_page_cache_fail_terminal(&cache, slot, 5u, token) ==
        S760_PAGE_CACHE_OK);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_FAILED);
    assert(s760_page_cache_reserve(&cache, 5u, 77u, 3u, 2u,
        crc32(payload, 2u), &retry_slot, &retry_token, &retry_created) ==
        S760_PAGE_CACHE_OK);
    assert(retry_created == 1 && retry_slot == slot && retry_token != token);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_LOADING);
    assert(s760_page_cache_complete(&cache, slot, 5u, retry_token, payload, 2u)
        == S760_PAGE_CACHE_OK);
    assert(cache.slots[slot].state == S760_PAGE_CACHE_READY);
}

static void test_unrelated_request_reclaims_terminal_failure_marker(void)
{
    s760_page_cache_t cache;
    uint8_t payload[2] = {0x51u, 0x62u};
    uint8_t failed_slot, next_slot;
    uint32_t failed_token, next_token;
    int created;
    s760_page_cache_init(&cache, 8u);
    assert(s760_page_cache_reserve(&cache, 8u, 10u, 0u, 2u,
        crc32(payload, 2u), &failed_slot, &failed_token, &created) ==
        S760_PAGE_CACHE_OK);
    assert(s760_page_cache_fail_terminal(&cache, failed_slot, 8u,
        failed_token) == S760_PAGE_CACHE_OK);
    assert(cache.slots[failed_slot].state == S760_PAGE_CACHE_FAILED);
    assert(s760_page_cache_reserve(&cache, 8u, 11u, 0u, 2u,
        crc32(payload, 2u), &next_slot, &next_token, &created) ==
        S760_PAGE_CACHE_OK);
    assert(created == 1 && next_slot == failed_slot);
    assert(cache.slots[next_slot].sample_id == 11u);
    assert(cache.slots[next_slot].state == S760_PAGE_CACHE_LOADING);
}

int main(void)
{
    test_load_publish_and_coalesce();
    test_bad_length_crc_and_failure();
    test_stale_completion_and_reused_slot();
    test_no_evict_loading_and_capacity();
    test_generation_barrier_and_old_handles();
    test_unpin_handle_validation();
    test_pin_count_overflow();
    test_stale_unpin_after_same_slot_recycling();
    test_terminal_failure_can_be_explicitly_retried();
    test_unrelated_request_reclaims_terminal_failure_marker();
    puts("S-760 page-cache state-machine tests: PASS");
    return 0;
}
