#include "s760_sample_page_request_consumer.h"

#define CONSUMER_BATCH S760_PAGE_REQUEST_QUEUE_MAX_DRAIN

static const s760_sample_directory_sample_t *find_sample(
    const s760_sample_directory_t *directory, uint32_t sample_id)
{
    uint16_t i;
    for (i = 0u; i < directory->sample_count; ++i) {
        if (directory->samples[i].sample_id == sample_id)
            return &directory->samples[i];
    }
    return 0;
}


static s760_page_cache_result_t reserve_with_one_eviction(
    s760_page_cache_t *cache,
    s760_page_request_consumer_workspace_t *workspace,
    const s760_page_request_t *request,
    const s760_sample_directory_page_t *page,
    uint8_t *slot, uint32_t *token, int *created)
{
    s760_page_cache_result_t result;
    uint32_t scanned;
    result = s760_page_cache_reserve(cache, request->generation,
        request->sample_id, request->page_index, page->payload_bytes,
        page->payload_crc32, slot, token, created);
    if (result != S760_PAGE_CACHE_ERR_FULL) return result;

    /* Only the main-loop consumer evicts. The cache's evict() repeats the
     * pin/state checks under its IRQ-masked metadata transition, so an ISR
     * pin racing this advisory scan cannot make a pinned page disappear. */
    for (scanned = 0u; scanned < S760_PAGE_CACHE_SLOT_COUNT; ++scanned) {
        uint8_t candidate = workspace->eviction_cursor;
        s760_page_cache_slot_t *victim = &cache->slots[candidate];
        workspace->eviction_cursor =
            (uint8_t)((candidate + 1u) % S760_PAGE_CACHE_SLOT_COUNT);
        if (victim->state != S760_PAGE_CACHE_READY ||
            victim->pin_count != 0u)
            continue;
        if (s760_page_cache_evict(cache, candidate) != S760_PAGE_CACHE_OK)
            continue;
        /* Exactly one retry; never spin or evict a second page. */
        return s760_page_cache_reserve(cache, request->generation,
            request->sample_id, request->page_index, page->payload_bytes,
            page->payload_crc32, slot, token, created);
    }
    return S760_PAGE_CACHE_ERR_FULL;
}

void s760_page_request_consumer_workspace_init(
    s760_page_request_consumer_workspace_t *workspace)
{
    if (workspace == 0) return;
    workspace->eviction_cursor = 0u;
}

void s760_page_request_consumer_process(
    s760_page_request_queue_t *queue,
    const s760_sample_directory_t *directory,
    s760_page_cache_t *cache,
    s760_page_request_consumer_workspace_t *workspace,
    s760_page_storage_read_fn storage_read,
    void *storage_context,
    s760_page_request_consumer_stats_t *stats)
{
    s760_page_request_t requests[CONSUMER_BATCH];
    uint32_t count, i;

    if (stats == 0) return;
    stats->drained = 0u;
    stats->stale_generation = 0u;
    stats->invalid_request = 0u;
    stats->coalesced = 0u;
    stats->reserved = 0u;
    stats->loaded = 0u;
    stats->storage_errors = 0u;
    stats->cache_errors = 0u;
    if (queue == 0 || directory == 0 || cache == 0 || workspace == 0 ||
        storage_read == 0 ||
        directory->sample_count > S760_SAMPLE_DIRECTORY_MAX_SAMPLES ||
        directory->page_count > S760_SAMPLE_DIRECTORY_MAX_PAGES)
        return;

    count = s760_page_request_queue_drain(queue, requests, CONSUMER_BATCH,
                                          CONSUMER_BATCH);
    stats->drained = count;
    for (i = 0u; i < count; ++i) {
        const s760_page_request_t *request = &requests[i];
        const s760_sample_directory_sample_t *sample;
        const s760_sample_directory_page_t *page;
        uint32_t global_page;
        uint8_t slot;
        uint32_t token;
        int created;
        s760_page_cache_result_t result;

        if (request->generation != cache->active_generation) {
            ++stats->stale_generation;
            continue;
        }
        sample = find_sample(directory, request->sample_id);
        if (sample == 0 || request->page_index >= sample->sample_page_count) {
            ++stats->invalid_request;
            continue;
        }
        global_page = sample->first_page_index + request->page_index;
        if (global_page >= directory->page_count) {
            ++stats->invalid_request;
            continue;
        }
        page = &directory->pages[global_page];
        if (page->sample_id != request->sample_id ||
            page->page_index != request->page_index ||
            page->payload_bytes == 0u ||
            page->payload_bytes > S760_PAGE_CACHE_PAYLOAD_BYTES) {
            ++stats->invalid_request;
            continue;
        }

        result = reserve_with_one_eviction(cache, workspace, request, page,
                                           &slot, &token, &created);
        if (result != S760_PAGE_CACHE_OK) {
            ++stats->cache_errors;
            continue;
        }
        if (!created) {
            ++stats->coalesced;
            continue;
        }
        ++stats->reserved;

        if (storage_read(storage_context, page->storage_offset, workspace->payload,
                         page->payload_bytes) != (int32_t)page->payload_bytes) {
            (void)s760_page_cache_fail(cache, slot, request->generation, token);
            ++stats->storage_errors;
            continue;
        }
        result = s760_page_cache_complete(cache, slot, request->generation,
                                          token, workspace->payload, page->payload_bytes);
        if (result != S760_PAGE_CACHE_OK) {
            ++stats->cache_errors;
            continue;
        }
        ++stats->loaded;
    }
}
