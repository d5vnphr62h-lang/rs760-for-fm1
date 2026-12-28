#ifndef S760_PAGE_CACHE_IRQ_H
#define S760_PAGE_CACHE_IRQ_H

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Platform boundary for the page cache's main-loop metadata critical sections.
 * The pinned Dinghy entry implements these wrappers in the same translation
 * unit that includes platform.c and fm1_irq.h. Keeping fm1_irq.h out of this
 * separately compiled module prevents duplicate platform fault/crash symbols.
 *
 * Call-context contract:
 * - lock/unlock are main-loop only and require interrupts enabled on entry;
 * - lock/unlock must not be nested or called from an already-masked section;
 * - unlock restores Dinghy's enabled-interrupt state via fm1_irq_on().
 */
void s760_page_cache_irq_lock(void);
void s760_page_cache_irq_unlock(void);

#ifdef __cplusplus
}
#endif

#endif
