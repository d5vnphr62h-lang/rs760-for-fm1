#include "s760_sample_page_request_consumer.h"

#define CONSUMER_BATCH S760_PAGE_REQUEST_QUEUE_MAX_DRAIN

static const s760_sample_directory_sample_t *find_sample(
    const s760_sample_directory_t *directory, uint32_t sample_id)
{
    uint16_t i;
    for (i = 0u; i < directory->sample_count; ++i)
        if (directory->samples[i].sample_id == sample_id)
            return &directory->samples[i];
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
    for (scanned = 0u; scanned < S760_PAGE_CACHE_SLOT_COUNT; ++scanned) {
        uint8_t candidate = workspace->eviction_cursor;
        s760_page_cache_slot_t *victim = &cache->slots[candidate];
        workspace->eviction_cursor =
            (uint8_t)((candidate + 1u) % S760_PAGE_CACHE_SLOT_COUNT);
        if (victim->state != S760_PAGE_CACHE_READY || victim->pin_count != 0u)
            continue;
        if (s760_page_cache_evict(cache, candidate) != S760_PAGE_CACHE_OK)
            continue;
        return s760_page_cache_reserve(cache, request->generation,
            request->sample_id, request->page_index, page->payload_bytes,
            page->payload_crc32, slot, token, created);
    }
    return S760_PAGE_CACHE_ERR_FULL;
}

void s760_page_request_consumer_workspace_init(
    s760_page_request_consumer_workspace_t *workspace)
{
    uint32_t i;
    if (workspace == 0) return;
    workspace->eviction_cursor = 0u;
    for (i = 0u; i < S760_PAGE_REQUEST_RETRY_CAPACITY; ++i) {
        workspace->retries[i].active = 0u;
        workspace->retries[i].retries_made = 0u;
        workspace->retries[i].delay_calls = 0u;
        workspace->retries[i].request.generation = 0u;
        workspace->retries[i].request.sample_id = 0u;
        workspace->retries[i].request.page_index = 0u;
    }
}

static int schedule_storage_retry(
    s760_page_request_consumer_workspace_t *workspace,
    const s760_page_request_t *request, uint8_t retries_made,
    s760_page_request_consumer_stats_t *stats)
{
    uint32_t i;
    if (retries_made > S760_PAGE_REQUEST_MAX_STORAGE_RETRIES) {
        ++stats->retry_exhausted;
        return 0;
    }
    for (i = 0u; i < S760_PAGE_REQUEST_RETRY_CAPACITY; ++i) {
        s760_page_request_retry_t *entry = &workspace->retries[i];
        if (entry->active != 0u) continue;
        entry->request = *request;
        entry->retries_made = retries_made;
        entry->delay_calls = (uint8_t)(1u << (retries_made - 1u));
        entry->active = 1u;
        return 1;
    }
    ++stats->retry_table_full;
    return 0;
}


static int retry_is_pending(
    const s760_page_request_consumer_workspace_t *workspace,
    const s760_page_request_t *request)
{
    uint32_t i;
    for (i = 0u; i < S760_PAGE_REQUEST_RETRY_CAPACITY; ++i) {
        const s760_page_request_retry_t *entry = &workspace->retries[i];
        if (entry->active != 0u &&
            entry->request.generation == request->generation &&
            entry->request.sample_id == request->sample_id &&
            entry->request.page_index == request->page_index)
            return 1;
    }
    return 0;
}

static void process_one_request(
    s760_page_request_queue_t *queue,
    const s760_page_request_t *request,
    const s760_sample_directory_t *directory,
    s760_page_cache_t *cache,
    s760_page_request_consumer_workspace_t *workspace,
    s760_page_storage_read_fn storage_read, void *storage_context,
    s760_page_request_consumer_stats_t *stats, uint8_t retries_made)
{
    const s760_sample_directory_sample_t *sample;
    const s760_sample_directory_page_t *page;
    uint32_t global_page, token;
    uint8_t slot;
    int created;
    s760_page_cache_result_t result;

    if (retries_made != 0u) ++stats->storage_retries;
    if (request->generation != cache->active_generation) {
        ++stats->stale_generation;
        return;
    }
    /* Duplicate ISR requests must not bypass an already scheduled backoff. */
    if (retry_is_pending(workspace, request)) {
        ++stats->coalesced;
        return;
    }
    sample = find_sample(directory, request->sample_id);
    if (sample == 0 || request->page_index >= sample->sample_page_count) {
        ++stats->invalid_request;
        return;
    }
    global_page = sample->first_page_index + request->page_index;
    if (global_page >= directory->page_count) {
        ++stats->invalid_request;
        return;
    }
    page = &directory->pages[global_page];
    if (page->sample_id != request->sample_id ||
        page->page_index != request->page_index || page->payload_bytes == 0u ||
        page->payload_bytes > S760_PAGE_CACHE_PAYLOAD_BYTES) {
        ++stats->invalid_request;
        return;
    }
    result = reserve_with_one_eviction(cache, workspace, request, page,
                                       &slot, &token, &created);
    if (result != S760_PAGE_CACHE_OK) {
        ++stats->cache_errors;
        if (result == S760_PAGE_CACHE_ERR_FULL)
            (void)s760_page_failure_publish_main(queue, request->generation,
                request->sample_id, request->page_index);
        return;
    }
    if (!created) {
        ++stats->coalesced;
        return;
    }
    ++stats->reserved;
    if (storage_read(storage_context, page->storage_offset, workspace->payload,
                     page->payload_bytes) != (int32_t)page->payload_bytes) {
        ++stats->storage_errors;
        if (retries_made < S760_PAGE_REQUEST_MAX_STORAGE_RETRIES &&
            schedule_storage_retry(workspace, request,
                (uint8_t)(retries_made + 1u), stats)) {
            (void)s760_page_cache_fail(cache, slot, request->generation, token);
        } else {
            /* No retry slot is available, or the retry limit was reached.
             * Publish a terminal marker so waiting voices are not stranded. */
            (void)s760_page_cache_fail_terminal(cache, slot,
                request->generation, token);
            if (retries_made >= S760_PAGE_REQUEST_MAX_STORAGE_RETRIES)
                ++stats->retry_exhausted;
        }
        return;
    }
    result = s760_page_cache_complete(cache, slot, request->generation,
                                      token, workspace->payload, page->payload_bytes);
    if (result != S760_PAGE_CACHE_OK) {
        ++stats->cache_errors;
        return;
    }
    ++stats->loaded;
}

void s760_page_request_consumer_process(
    s760_page_request_queue_t *queue,
    const s760_sample_directory_t *directory,
    s760_page_cache_t *cache,
    s760_page_request_consumer_workspace_t *workspace,
    s760_page_storage_read_fn storage_read, void *storage_context,
    s760_page_request_consumer_stats_t *stats)
{
    s760_page_request_t requests[CONSUMER_BATCH];
    s760_page_request_t due_retries[S760_PAGE_REQUEST_RETRY_CAPACITY];
    uint8_t due_retry_counts[S760_PAGE_REQUEST_RETRY_CAPACITY];
    uint32_t due_count = 0u;
    uint32_t count = 0u, i, budget = CONSUMER_BATCH;

    if (stats == 0) return;
    stats->drained = stats->stale_generation = stats->invalid_request = 0u;
    stats->coalesced = stats->reserved = stats->loaded = 0u;
    stats->storage_errors = stats->cache_errors = 0u;
    stats->storage_retries = stats->retry_exhausted = stats->retry_table_full = 0u;
    if (queue == 0 || directory == 0 || cache == 0 || workspace == 0 ||
        storage_read == 0 ||
        directory->sample_count > S760_SAMPLE_DIRECTORY_MAX_SAMPLES ||
        directory->page_count > S760_SAMPLE_DIRECTORY_MAX_PAGES)
        return;

    /* Snapshot due retries before processing any of them. A retry scheduled
     * by a failing retry must not have its backoff decremented in this call. */
    for (i = 0u; i < S760_PAGE_REQUEST_RETRY_CAPACITY; ++i) {
        s760_page_request_retry_t *entry = &workspace->retries[i];
        if (entry->active == 0u) continue;
        if (entry->request.generation != cache->active_generation) {
            entry->active = 0u;
            ++stats->stale_generation;
            continue;
        }
        if (entry->delay_calls != 0u) {
            --entry->delay_calls;
            continue;
        }
        due_retries[due_count] = entry->request;
        due_retry_counts[due_count] = entry->retries_made;
        ++due_count;
        entry->active = 0u;
    }
    for (i = 0u; i < due_count && budget != 0u; ++i) {
        process_one_request(queue, &due_retries[i], directory, cache, workspace,
            storage_read, storage_context, stats, due_retry_counts[i]);
        --budget;
    }

    count = s760_page_request_queue_drain(queue, requests, budget, budget);
    stats->drained = count;
    for (i = 0u; i < count; ++i)
        process_one_request(queue, &requests[i], directory, cache, workspace,
            storage_read, storage_context, stats, 0u);
}
