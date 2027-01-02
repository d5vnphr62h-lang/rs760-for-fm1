#include "s760_page_pipeline_ready.h"

#if defined(__GNUC__) || defined(__clang__)
#define S760_PAGE_PIPELINE_COMPILER_BARRIER() __asm__ volatile ("" ::: "memory")
#else
#define S760_PAGE_PIPELINE_COMPILER_BARRIER() do { } while (0)
#endif

int s760_page_pipeline_ready_isr(const s760_page_pipeline_ready_t *gate)
{
    uint8_t ready;
    if (gate == 0) return 0;
    ready = gate->ready;
    if (ready != 1u) return 0;
    /* Acquire-side compiler barrier: do not allow subsequent pipeline reads
     * to move before the successful readiness observation. */
    S760_PAGE_PIPELINE_COMPILER_BARRIER();
    return 1;
}

int s760_page_pipeline_publish_ready(s760_page_pipeline_ready_t *gate)
{
    if (gate == 0 || gate->ready != 0u) return 0;
    /* Release-side compiler barrier: all initialization and validation writes
     * must remain before the volatile publication store. */
    S760_PAGE_PIPELINE_COMPILER_BARRIER();
    gate->ready = 1u;
    return 1;
}
