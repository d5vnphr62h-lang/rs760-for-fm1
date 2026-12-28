#ifndef S760_PAGE_CACHE_IRQ_H
#define S760_PAGE_CACHE_IRQ_H

/* Target adapter for the pinned Dinghy/FM-1 HAL semantics.
 *
 * The pinned fm1_irq_off/on primitives are exactly CLI and CSYNC; STI.
 * This is deliberately NOT a save/restore API: unlock always enables global
 * interrupts. Contract: main-loop only, global IRQs enabled on entry, no
 * nesting, and never callable from an ISR or an already-masked section.
 * The audio ISR is the only caller of cache pin/unpin; those APIs do not
 * acquire this main-loop lock.
 *
 * The test-only seam lets the host test assert lock balance without trying
 * to assemble PI32v2 instructions on the host compiler. Production builds
 * must not define S760_PAGE_CACHE_IRQ_TEST.
 */
#ifdef S760_PAGE_CACHE_IRQ_TEST
void fm1_irq_off(void);
void fm1_irq_on(void);
static inline void s760_page_cache_irq_lock(void) { fm1_irq_off(); }
static inline void s760_page_cache_irq_unlock(void) { fm1_irq_on(); }
#else
static inline void s760_page_cache_irq_lock(void)
{
    __asm__ volatile ("cli" ::: "memory");
}
static inline void s760_page_cache_irq_unlock(void)
{
    __asm__ volatile ("csync\n\tsti" ::: "memory");
}
#endif

#endif
