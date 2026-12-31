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

typedef struct {
    /* Caller-owned fixed workspace; keep the 1024-byte staging buffer out of
     * the main-loop stack. One workspace is required per consumer instance. */
    uint8_t payload[S760_PAGE_CACHE_PAYLOAD_BYTES];
    /* Main-loop-only round-robin starting point for safe READY-page eviction. */
    uint8_t eviction_cursor;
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
} s760_page_request_consumer_stats_t;

/* Main-loop only. Performs at most eight requests and synchronous storage
 * reads only for newly reserved cache entries. On CACHE_FULL, scans at most
 * eight slots from eviction_cursor, evicts only unpinned READY pages, and
 * retries the reservation once. LOADING and pinned pages are never evicted.
 * The storage callback must return exactly 'bytes' after filling that many
 * stable bytes; negative values indicate failure. */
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
