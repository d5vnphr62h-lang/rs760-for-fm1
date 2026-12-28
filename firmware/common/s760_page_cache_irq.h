#ifndef S760_PAGE_CACHE_IRQ_H
#define S760_PAGE_CACHE_IRQ_H

/* Target adapter for the pinned Dinghy/FM-1 HAL.
 *
 * The cache calls these only from main-loop APIs. The audio ISR is the only
 * caller of pin/unpin and is excluded while a main-loop metadata transition
 * runs. This adapter is deliberately NOT a save/restore API: the pinned
 * fm1_irq_on() always executes STI and does not restore prior interrupt state.
 *
 * Contract: caller is in normal main-loop context with global IRQs enabled;
 * no nesting, no invocation from ISR, and no surrounding masked section.
 */
#include "fm1_irq.h"

static inline void s760_page_cache_irq_lock(void)
{
    fm1_irq_off();
}

static inline void s760_page_cache_irq_unlock(void)
{
    fm1_irq_on();
}

#endif
