#include "../firmware/common/s760_sample_page_request_consumer.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t bytes[64];
    uint32_t reads;
    int fail;
    int32_t short_read;
} fake_storage_t;

static int fake_read(void *context, uint32_t offset, void *destination,
                     uint32_t bytes)
{
    fake_storage_t *storage = (fake_storage_t *)context;
    ++storage->reads;
    if (storage->fail || offset > sizeof storage->bytes ||
        bytes > sizeof storage->bytes - offset) return -1;
    memcpy(destination, storage->bytes + offset, bytes);
    return storage->short_read ? (int32_t)bytes - 1 : (int32_t)bytes;
}

static void setup_directory(s760_sample_directory_t *d, fake_storage_t *s)
{
    uint32_t i;
    memset(d, 0, sizeof *d);
    for (i = 0u; i < 8u; ++i) s->bytes[i] = (uint8_t)(i + 11u);
    d->sample_count = 1u;
    d->page_count = 1u;
    d->samples[0].sample_id = 42u;
    d->samples[0].first_page_index = 0u;
    d->samples[0].sample_page_count = 1u;
    d->pages[0].sample_id = 42u;
    d->pages[0].page_index = 0u;
    d->pages[0].storage_offset = 4u;
    d->pages[0].payload_bytes = 8u;
    d->pages[0].payload_crc32 = s760_sample_directory_crc32(s->bytes + 4u, 8u);
}

static void test_load_and_duplicate_coalescing(void)
{
    s760_page_request_queue_t q;
    s760_page_cache_t cache;
    s760_sample_directory_t directory;
    fake_storage_t storage;
    s760_page_request_consumer_stats_t stats;
    s760_page_request_consumer_workspace_t workspace;
    s760_page_request_consumer_workspace_init(&workspace);

    s760_page_request_consumer_workspace_init(&workspace);
    memset(&storage, 0, sizeof storage);
    setup_directory(&directory, &storage);
    s760_page_request_queue_init(&q);
    s760_page_cache_init(&cache, 7u);
    assert(s760_page_request_queue_push_isr(&q, 7u, 42u, 0u));
    assert(s760_page_request_queue_push_isr(&q, 7u, 42u, 0u));
    s760_page_request_consumer_process(&q, &directory, &cache, &workspace,
                                       fake_read, &storage, &stats);
    assert(stats.drained == 2u);
    assert(stats.reserved == 1u);
    assert(stats.loaded == 1u);
    assert(stats.coalesced == 1u);
    assert(storage.reads == 1u);
    assert(cache.slots[0].state == S760_PAGE_CACHE_READY);
    assert(cache.slots[0].actual_bytes == 8u);
}

static void test_stale_and_invalid_requests(void)
{
    s760_page_request_queue_t q;
    s760_page_cache_t cache;
    s760_sample_directory_t directory;
    fake_storage_t storage;
    s760_page_request_consumer_stats_t stats;
    s760_page_request_consumer_workspace_t workspace;
    s760_page_request_consumer_workspace_init(&workspace);

    memset(&storage, 0, sizeof storage);
    setup_directory(&directory, &storage);
    s760_page_request_queue_init(&q);
    s760_page_cache_init(&cache, 9u);
    assert(s760_page_request_queue_push_isr(&q, 8u, 42u, 0u));
    assert(s760_page_request_queue_push_isr(&q, 9u, 999u, 0u));
    assert(s760_page_request_queue_push_isr(&q, 9u, 42u, 4u));
    s760_page_request_consumer_process(&q, &directory, &cache, &workspace,
                                       fake_read, &storage, &stats);
    assert(stats.stale_generation == 1u);
    assert(stats.invalid_request == 2u);
    assert(storage.reads == 0u);
}

static void test_storage_failure_and_crc_failure(void)
{
    s760_page_request_queue_t q;
    s760_page_cache_t cache;
    s760_sample_directory_t directory;
    fake_storage_t storage;
    s760_page_request_consumer_stats_t stats;
    s760_page_request_consumer_workspace_t workspace;
    s760_page_request_consumer_workspace_init(&workspace);

    memset(&storage, 0, sizeof storage);
    setup_directory(&directory, &storage);
    s760_page_request_queue_init(&q);
    s760_page_cache_init(&cache, 2u);
    storage.fail = 1;
    assert(s760_page_request_queue_push_isr(&q, 2u, 42u, 0u));
    s760_page_request_consumer_process(&q, &directory, &cache, &workspace,
                                       fake_read, &storage, &stats);
    assert(stats.storage_errors == 1u);
    assert(cache.slots[0].state == S760_PAGE_CACHE_EMPTY);

    /* Isolate the short-read case from the previous failure's scheduled retry. */
    s760_page_request_consumer_workspace_init(&workspace);
    storage.fail = 0;
    storage.short_read = 1;
    assert(s760_page_request_queue_push_isr(&q, 2u, 42u, 0u));
    s760_page_request_consumer_process(&q, &directory, &cache, &workspace,
                                       fake_read, &storage, &stats);
    assert(stats.storage_errors == 1u);
    assert(cache.slots[0].state == S760_PAGE_CACHE_EMPTY);

    /* Isolate CRC validation from the short-read retry record as well. */
    s760_page_request_consumer_workspace_init(&workspace);
    storage.short_read = 0;
    directory.pages[0].payload_crc32 ^= 1u;
    assert(s760_page_request_queue_push_isr(&q, 2u, 42u, 0u));
    s760_page_request_consumer_process(&q, &directory, &cache, &workspace,
                                       fake_read, &storage, &stats);
    assert(stats.cache_errors == 1u);
    assert(cache.slots[0].state == S760_PAGE_CACHE_EMPTY);
}


static void test_cache_full_evicts_only_unpinned_ready_and_retries_once(void)
{
    s760_page_request_queue_t q;
    s760_page_cache_t cache;
    s760_sample_directory_t directory;
    fake_storage_t storage;
    s760_page_request_consumer_stats_t stats;
    s760_page_request_consumer_workspace_t workspace;
    s760_page_request_consumer_workspace_init(&workspace);
    s760_page_cache_handle_t pinned;
    uint8_t slot;
    uint32_t token, i;
    int created;

    memset(&storage, 0, sizeof storage);
    setup_directory(&directory, &storage);
    s760_page_request_queue_init(&q);
    s760_page_cache_init(&cache, 2u);
    memset(&workspace, 0, sizeof workspace);

    /* Occupy all eight slots with unrelated READY pages. */
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i) {
        assert(s760_page_cache_reserve(&cache, 2u, 100u + i, 0u, 8u,
            s760_sample_directory_crc32(storage.bytes, 8u),
            &slot, &token, &created) == S760_PAGE_CACHE_OK);
        assert(created == 1);
        assert(s760_page_cache_complete(&cache, slot, 2u, token,
            storage.bytes, 8u) == S760_PAGE_CACHE_OK);
    }
    /* Slot zero is pinned and must survive the recovery scan. */
    assert(s760_page_cache_pin(&cache, 0u, &pinned) == S760_PAGE_CACHE_OK);
    assert(s760_page_request_queue_push_isr(&q, 2u, 42u, 0u));

    s760_page_request_consumer_process(&q, &directory, &cache, &workspace,
        fake_read, &storage, &stats);

    assert(stats.drained == 1u);
    assert(stats.loaded == 1u);
    assert(stats.cache_errors == 0u);
    assert(cache.slots[0].state == S760_PAGE_CACHE_READY);
    assert(cache.slots[0].pin_count == 1u);
    assert(cache.slots[1].state == S760_PAGE_CACHE_READY);
    assert(cache.slots[1].sample_id == 42u);
    assert(cache.slots[1].page_index == 0u);
    assert(s760_page_cache_unpin(&cache, &pinned) == S760_PAGE_CACHE_OK);
}

int main(void)
{
    test_load_and_duplicate_coalescing();
    test_stale_and_invalid_requests();
    test_storage_failure_and_crc_failure();
    test_cache_full_evicts_only_unpinned_ready_and_retries_once();
    puts("S-760 page request consumer tests: PASS");
    return 0;
}
