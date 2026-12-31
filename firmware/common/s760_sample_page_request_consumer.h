#ifndef S760_SAMPLE_PAGE_REQUEST_CONSUMER_H
#define S760_SAMPLE_PAGE_REQUEST_CONSUMER_H

#include <stdint.h>
#include "s760_page_request_queue.h"
#include "s760_sample_directory.h"
#include "s760_sample_page_cache.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Return the exact byte count on success; return a negative value on I/O
 * failure. Short reads are rejected rather than treated as valid payloads. */
typedef int32_t (*s760_page_storage_read_fn)(void *context, uint32_t offset,
                                             void *destination, uint32_t bytes);

#define S760_PAGE_REQUEST_RETRY_CAPACITY S760_PAGE_REQUEST_QUEUE_MAX_DRAIN
#define S760_PAGE_REQUEST_MAX_STORAGE_RETRIES 3u

typedef struct {
    s760_page_request_t request;
    uint8_t active;
    uint8_t retries_made;
    uint8_t delay_calls;
} s760_page_request_retry_t;

typedef struct {
    /* Caller-owned fixed workspace; keep staging storage off the main-loop stack. */
    uint8_t payload[S760_PAGE_CACHE_PAYLOAD_BYTES];
    /* Main-loop-only round-robin starting point for safe READY-page eviction. */
    uint8_t eviction_cursor;
    /* Main-loop-owned retry table; never written by the ISR producer. */
    s760_page_request_retry_t retries[S760_PAGE_REQUEST_RETRY_CAPACITY];
} s760_page_request_consumer_workspace_t;

/* Initialize before first consumer_process() call. */
void s760_page_request_consumer_workspace_init(
    s760_page_request_consumer_workspace_t *workspace);

typedef struct {
    uint32_t drained;
    uint32_t stale_generation;
    uint32_t invalid_request;
    uint32_t coalesced;
    uint32_t reserved;
    uint32_t loaded;
    uint32_t storage_errors;
    uint32_t cache_errors;
    uint32_t storage_retries;
    uint32_t retry_exhausted;
    uint32_t retry_table_full;
} s760_page_request_consumer_stats_t;

/* Main-loop only. Performs at most eight total attempts per call, servicing
 * due storage retries before fresh queue requests. A storage failure is
 * retried at most three times after delays of 1, 2, then 4 consumer calls.
 * Retry state is fixed-capacity and generation-scoped. Retry-table exhaustion
 * publishes a terminal page-failure marker instead of stranding the voice.
 * On CACHE_FULL, scans
 * at most eight slots, evicts only unpinned READY pages, and retries reserve
 * once. LOADING and pinned pages are never evicted. */
void s760_page_request_consumer_process(
    s760_page_request_queue_t *queue,
    const s760_sample_directory_t *directory,
    s760_page_cache_t *cache,
    s760_page_request_consumer_workspace_t *workspace,
    s760_page_storage_read_fn storage_read,
    void *storage_context,
    s760_page_request_consumer_stats_t *stats);

#ifdef __cplusplus
}
#endif
#endif
