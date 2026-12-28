#include "s760_page_pipeline_ready.h"

int s760_page_pipeline_ready_isr(const s760_page_pipeline_ready_t *gate)
{
    if (gate == 0) return 0;
    return gate->ready == 1u;
}

int s760_page_pipeline_publish_ready(s760_page_pipeline_ready_t *gate)
{
    if (gate == 0 || gate->ready != 0u) return 0;
#if defined(__GNUC__) || defined(__clang__)
    __asm__ volatile ("" ::: "memory");
#endif
    gate->ready = 1u;
    return 1;
}
