#ifndef S760_PAGE_CACHE_IRQ_H
#define S760_PAGE_CACHE_IRQ_H

/* Target adapter for the pinned Dinghy/FM-1 HAL semantics.
 *
 * The pinned fm1_irq_off/on primitives are exactly CLI and CSYNC; STI.
 * Keep these tiny operations local rather than including fm1_irq.h, which
 * also declares application-owned fault handlers and unrelated vector setup.
 *
 * This is deliberately NOT a save/restore API: unlock always enables global
 * interrupts. Contract: main-loop only, global IRQs enabled on entry, no
 * nesting, and never callable from an ISR or an already-masked section.
 * The audio ISR is the only caller of cache pin/unpin; those APIs do not
 * acquire this main-loop lock.
 */
static inline void s760_page_cache_irq_lock(void)
{
    __asm__ volatile ("cli" ::: "memory");
}

static inline void s760_page_cache_irq_unlock(void)
{
    __asm__ volatile ("csync\n\tsti" ::: "memory");
}

#endif
