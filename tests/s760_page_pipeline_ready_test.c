#include "../firmware/common/s760_page_pipeline_ready.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void test_static_zero_gate_blocks_until_publish(void)
{
    /* Static storage is guaranteed zero-initialized before application code. */
    static s760_page_pipeline_ready_t gate;
    assert(gate.ready == 0u);
    assert(!s760_page_pipeline_ready_isr(&gate));

    /* Deterministic deferred-ISR probes between initialization steps. The
     * simulated ISR must not touch any pipeline object before publication. */
    assert(!s760_page_pipeline_ready_isr(&gate)); /* queue initialized */
    assert(!s760_page_pipeline_ready_isr(&gate)); /* cache initialized */
    assert(!s760_page_pipeline_ready_isr(&gate)); /* workspace assigned */
    assert(!s760_page_pipeline_ready_isr(&gate)); /* directory validated */

    assert(s760_page_pipeline_publish_ready(&gate));
    assert(s760_page_pipeline_ready_isr(&gate));
    assert(!s760_page_pipeline_publish_ready(&gate));
    assert(s760_page_pipeline_ready_isr(&gate));
}

static void test_null_is_rejected(void)
{
    assert(!s760_page_pipeline_ready_isr(0));
    assert(!s760_page_pipeline_publish_ready(0));
}

int main(void)
{
    test_static_zero_gate_blocks_until_publish();
    test_null_is_rejected();
    puts("S-760 page pipeline readiness tests: PASS");
    return 0;
}
