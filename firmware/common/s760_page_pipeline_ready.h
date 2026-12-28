#ifndef S760_PAGE_PIPELINE_READY_H
#define S760_PAGE_PIPELINE_READY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One-shot publication gate for a statically allocated G2 pipeline.
 *
 * Ownership requirements:
 * - The gate has static storage duration and is zero-initialized by C startup.
 * - No code writes ready before the main-loop initialization sequence.
 * - The ISR checks this gate before touching the queue, cache, directory, or
 *   any pipeline-owned pointer.
 * - Main loop initializes queue/cache/workspace and validates the directory,
 *   then publishes ready exactly once.
 * - This gate does not initialize or validate any object itself.
 *
 * A local/uninitialized gate is not valid. Reinitialization/reset while the
 * ISR can run is not supported. The single-byte ready flag is the publication
 * point; compiler barriers order prior initialization writes before publication and prevent subsequent ISR pipeline reads from moving before a successful ready observation.
 */
typedef struct {
    volatile uint8_t ready;
} s760_page_pipeline_ready_t;

/* Safe for a static zero-initialized object. */
int s760_page_pipeline_ready_isr(const s760_page_pipeline_ready_t *gate);

/* Main-loop only; call once after every referenced object is initialized and
 * the directory has passed validation. Returns 1 on first publication, 0 if
 * the gate was invalid or had already been published. */
int s760_page_pipeline_publish_ready(s760_page_pipeline_ready_t *gate);

#ifdef __cplusplus
}
#endif
#endif
