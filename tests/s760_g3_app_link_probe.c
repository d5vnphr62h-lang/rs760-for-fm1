/*
 * Compile/link-only G3 retention probe for the candidate FM-1 application.
 *
 * This function is retained as a link root but is never called by startup,
 * app_main(), or app_audio(). It performs no storage reads and does not
 * activate playback. Its static instances force the linker to account for
 * the complete G3 object graph alongside the candidate app.
 */
#include <stdint.h>
#include "s760_paged_pcm.h"
#include "s760_sample_page_request_consumer.h"

#define S760_G3_LINK_OUTPUT_RATE_HZ 44100u
#define S760_G3_LINK_RELEASE_MS 120u

static s760_sample_directory_t g3_link_directory;
static s760_page_cache_t g3_link_cache;
static s760_page_request_queue_t g3_link_queue;
static s760_page_request_consumer_workspace_t g3_link_workspace;
static s760_page_request_consumer_stats_t g3_link_stats;
static s760_paged_pcm_engine_t g3_link_engine;

static const s760_paged_pcm_source_t g3_link_source = {
    &g3_link_directory,
    &g3_link_cache,
    &g3_link_queue
};

static int32_t g3_link_storage_read(void *context, uint32_t offset,
                                    void *destination, uint32_t bytes)
{
    (void)context;
    (void)offset;
    (void)destination;
    (void)bytes;
    /* The queue is empty in this probe; no physical storage access is allowed. */
    return -1;
}

__attribute__((used, noinline))
int s760_g3_app_link_probe(int32_t *interleaved_stereo_q15, uint32_t frames)
{
    s760_page_request_queue_init(&g3_link_queue);
    s760_page_cache_init(&g3_link_cache, 1u);
    s760_page_request_consumer_workspace_init(&g3_link_workspace);
    s760_paged_pcm_init(&g3_link_engine, &g3_link_source,
                        S760_G3_LINK_OUTPUT_RATE_HZ,
                        S760_G3_LINK_RELEASE_MS);
    s760_page_request_consumer_process(
        &g3_link_queue, &g3_link_directory, &g3_link_cache,
        &g3_link_workspace, g3_link_storage_read, 0, &g3_link_stats);
    return s760_paged_pcm_render(&g3_link_engine,
                                 interleaved_stereo_q15, frames);
}
