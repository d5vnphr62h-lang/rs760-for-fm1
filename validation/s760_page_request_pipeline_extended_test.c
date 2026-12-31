#include "s760_sample_page_request_consumer.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Static fixtures avoid using target-like large directory/cache objects on
 * the host test stack. This is a characterization harness, not ISR timing. */
static s760_page_request_queue_t queue_state;
static s760_page_cache_t cache_state;
static s760_sample_directory_t directory_state;
static s760_page_request_consumer_workspace_t workspace_state;
static s760_page_request_consumer_stats_t stats_state;

typedef struct {
    uint8_t bytes[64];
    uint32_t reads;
    int fail;
} fake_storage_t;

static int32_t fake_read(void *context, uint32_t offset,
                         void *destination, uint32_t bytes)
{
    fake_storage_t *storage = (fake_storage_t *)context;
    ++storage->reads;
    if (storage->fail || offset > sizeof storage->bytes ||
        bytes > sizeof storage->bytes - offset)
        return -1;
    memcpy(destination, storage->bytes + offset, bytes);
    return (int32_t)bytes;
}

static void setup_pages(fake_storage_t *storage, uint32_t page_count)
{
    uint32_t i;
    memset(&directory_state, 0, sizeof directory_state);
    memset(storage, 0, sizeof *storage);
    directory_state.sample_count = 1u;
    directory_state.page_count = page_count;
    directory_state.samples[0].sample_id = 42u;
    directory_state.samples[0].first_page_index = 0u;
    directory_state.samples[0].sample_page_count = page_count;
    directory_state.samples[0].total_frames = page_count;
    directory_state.samples[0].sample_rate_hz = 44100u;
    directory_state.samples[0].root_key = 60u;

    for (i = 0u; i < page_count; ++i) {
        uint8_t *payload = storage->bytes + i * 2u;
        s760_sample_directory_page_t *page = &directory_state.pages[i];
        payload[0] = (uint8_t)(0x20u + i);
        payload[1] = (uint8_t)(0x40u + i);
        page->sample_id = 42u;
        page->page_index = i;
        page->first_frame = i;
        page->storage_offset = i * 2u;
        page->frame_count = 1u;
        page->payload_bytes = 2u;
        page->payload_crc32 = s760_sample_directory_crc32(payload, 2u);
    }
    s760_page_request_consumer_workspace_init(&workspace_state);
    s760_page_request_queue_init(&queue_state);
    s760_page_cache_init(&cache_state, 1u);
}

static void test_consumer_drains_at_most_eight_and_recovers_cache_full(void)
{
    fake_storage_t storage;
    uint32_t i;
    setup_pages(&storage, 9u);
    for (i = 0u; i < 9u; ++i)
        assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, i));

    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.drained == 8u);
    assert(stats_state.loaded == 8u);
    assert(stats_state.cache_errors == 0u);
    assert(storage.reads == 8u);
    assert(!s760_page_request_queue_is_empty(&queue_state));

    /* All eight slots are occupied. The ninth request causes one safe
     * unpinned READY eviction and exactly one reserve retry. */
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.drained == 1u);
    assert(stats_state.loaded == 1u);
    assert(stats_state.cache_errors == 0u);
    assert(storage.reads == 9u);
    assert(s760_page_request_queue_is_empty(&queue_state));
    assert(cache_state.slots[0].state == S760_PAGE_CACHE_READY);
    assert(cache_state.slots[0].page_index == 8u);
}

static void test_generation_change_discards_old_queued_request(void)
{
    fake_storage_t storage;
    setup_pages(&storage, 1u);
    assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, 0u));
    assert(s760_page_cache_activate_generation(&cache_state, 2u) ==
           S760_PAGE_CACHE_OK);

    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.drained == 1u);
    assert(stats_state.stale_generation == 1u);
    assert(stats_state.loaded == 0u);
    assert(storage.reads == 0u);
}

static void test_new_request_respects_pending_storage_retry(void)
{
    fake_storage_t storage;
    setup_pages(&storage, 1u);
    storage.fail = 1;

    assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, 0u));
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.storage_errors == 1u);
    assert(storage.reads == 1u);
    assert(cache_state.slots[0].state == S760_PAGE_CACHE_EMPTY);

    /* A fresh duplicate is coalesced while the bounded retry is waiting. */
    assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, 0u));
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.coalesced == 1u);
    assert(storage.reads == 1u);

    /* The scheduled retry runs after the one-call backoff interval. */
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.storage_errors == 1u);
    assert(stats_state.storage_retries == 1u);
    assert(storage.reads == 2u);
    assert(cache_state.slots[0].state == S760_PAGE_CACHE_EMPTY);
}

static void test_storage_retry_backoff_is_bounded(void)
{
    fake_storage_t storage;
    setup_pages(&storage, 1u);
    storage.fail = 1;
    assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, 0u));

    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.storage_errors == 1u);
    assert(storage.reads == 1u);

    /* A duplicate producer request cannot bypass the pending backoff. */
    assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, 0u));
    /* First backoff interval: one complete consumer call without a read. */
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 1u);
    assert(stats_state.coalesced == 1u);

    /* Retry 1 fails; the next interval is two complete calls. */
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.storage_errors == 1u);
    assert(storage.reads == 2u);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 2u);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 2u);

    /* Retry 2 fails; the final interval is four complete calls. */
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.storage_errors == 1u);
    assert(storage.reads == 3u);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 3u);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 3u);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 3u);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 3u);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.storage_errors == 1u);
    assert(stats_state.retry_exhausted == 1u);
    assert(storage.reads == 4u);

    /* Exhaustion clears the record; no further storage attempt occurs. */
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 4u);
}

static void test_storage_retry_recovers_and_generation_change_cancels(void)
{
    fake_storage_t storage;
    setup_pages(&storage, 1u);
    storage.fail = 1;
    assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, 0u));
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 1u);

    storage.fail = 0;
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 1u);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 2u);
    assert(stats_state.storage_retries == 1u);
    assert(cache_state.slots[0].state == S760_PAGE_CACHE_READY);

    /* A pending retry from an old generation is discarded without I/O. */
    setup_pages(&storage, 1u);
    storage.fail = 1;
    assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, 0u));
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 1u);
    assert(s760_page_cache_activate_generation(&cache_state, 2u) ==
           S760_PAGE_CACHE_OK);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.stale_generation == 1u);
    assert(storage.reads == 1u);
}

static void test_terminal_failure_marker_and_fresh_request_recovery(void)
{
    fake_storage_t storage;
    setup_pages(&storage, 1u);
    storage.fail = 1;
    assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, 0u));
    /* Initial attempt plus three bounded retries. */
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.retry_exhausted == 1u);
    assert(storage.reads == 4u);
    assert(cache_state.slots[0].state == S760_PAGE_CACHE_FAILED);

    /* A new explicit request reuses the FAILED key and performs a fresh read. */
    storage.fail = 0;
    assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, 0u));
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(storage.reads == 5u);
    assert(stats_state.loaded == 1u);
    assert(cache_state.slots[0].state == S760_PAGE_CACHE_READY);
}

static void test_retry_table_full_publishes_terminal_failure(void)
{
    fake_storage_t storage;
    uint32_t i, failed = 0u;
    setup_pages(&storage, 9u);
    storage.fail = 1;
    for (i = 0u; i < 9u; ++i)
        assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, i));
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.storage_errors == 8u);
    assert(stats_state.retry_table_full == 0u);
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.storage_errors == 1u);
    assert(stats_state.retry_table_full == 1u);
    assert(storage.reads == 9u);
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i)
        if (cache_state.slots[i].state == S760_PAGE_CACHE_FAILED) ++failed;
    assert(failed == 1u);
}

static void test_all_pinned_cache_full_publishes_reverse_failure(void)
{
    fake_storage_t storage;
    s760_page_cache_handle_t handles[S760_PAGE_CACHE_SLOT_COUNT];
    s760_page_request_t failure;
    uint32_t i;
    uint8_t slot;
    uint32_t token;
    int created;
    setup_pages(&storage, 1u);
    /* Fill and pin every cache slot; no safe eviction is possible. */
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i) {
        assert(s760_page_cache_reserve(&cache_state, 1u, 100u + i, 0u,
            2u, s760_sample_directory_crc32(storage.bytes, 2u),
            &slot, &token, &created) == S760_PAGE_CACHE_OK);
        assert(created == 1);
        assert(s760_page_cache_complete(&cache_state, slot, 1u, token,
            storage.bytes, 2u) == S760_PAGE_CACHE_OK);
        assert(s760_page_cache_pin(&cache_state, slot, &handles[i]) ==
            S760_PAGE_CACHE_OK);
    }
    assert(s760_page_request_queue_push_isr(&queue_state, 1u, 42u, 0u));
    s760_page_request_consumer_process(&queue_state, &directory_state,
        &cache_state, &workspace_state, fake_read, &storage, &stats_state);
    assert(stats_state.cache_errors == 1u);
    assert(s760_page_failure_pop_isr(&queue_state, &failure) == 1);
    assert(failure.generation == 1u && failure.sample_id == 42u &&
           failure.page_index == 0u);
    assert(s760_page_failure_pop_isr(&queue_state, &failure) == 0);
    for (i = 0u; i < S760_PAGE_CACHE_SLOT_COUNT; ++i)
        assert(s760_page_cache_unpin(&cache_state, &handles[i]) ==
            S760_PAGE_CACHE_OK);
}

static void test_reverse_failure_ring_overflow_is_sticky_and_bounded(void)
{
    s760_page_request_t failure;
    uint32_t i;
    setup_pages(&(fake_storage_t){0}, 1u);
    for (i = 0u; i < S760_PAGE_FAILURE_QUEUE_CAPACITY - 1u; ++i)
        assert(s760_page_failure_publish_main(&queue_state, 1u, 42u, i) == 1);
    assert(s760_page_failure_publish_main(&queue_state, 1u, 42u, 99u) == 0);
    assert(s760_page_failure_take_overflow_isr(&queue_state) == 1);
    assert(s760_page_failure_take_overflow_isr(&queue_state) == 0);
    for (i = 0u; i < S760_PAGE_FAILURE_QUEUE_CAPACITY - 1u; ++i) {
        assert(s760_page_failure_pop_isr(&queue_state, &failure) == 1);
        assert(failure.generation == 1u && failure.sample_id == 42u);
        assert(failure.page_index == i);
    }
    assert(s760_page_failure_pop_isr(&queue_state, &failure) == 0);
}

int main(void)
{
    test_consumer_drains_at_most_eight_and_recovers_cache_full();
    test_generation_change_discards_old_queued_request();
    test_new_request_respects_pending_storage_retry();
    test_storage_retry_backoff_is_bounded();
    test_storage_retry_recovers_and_generation_change_cancels();
    test_terminal_failure_marker_and_fresh_request_recovery();
    test_retry_table_full_publishes_terminal_failure();
    test_all_pinned_cache_full_publishes_reverse_failure();
    test_reverse_failure_ring_overflow_is_sticky_and_bounded();
    puts("S-760 page request pipeline extended characterization: PASS");
    return 0;
}
