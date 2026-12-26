#ifndef S760_FM1_IRQ_CRITICAL_H
#define S760_FM1_IRQ_CRITICAL_H

#include <stdint.h>
#include "../common/s760_audio_runtime.h"

/*
 * Dinghy 0.6.1 adapter for the runtime's short slot-publication critical
 * section. These callbacks are MAIN-LOOP ONLY: fm1_irq_off() masks CPU
 * interrupts and fm1_irq_on() executes csync + sti. Do not call from an ISR,
 * and do not use around flash I/O. The runtime callback must remain short.
 *
 * The adapter intentionally restores the normal enabled state rather than
 * preserving an arbitrary prior state; the supported caller is app_main(),
 * entered only after fm1_irq_enable_all().
 */
static uint32_t s760_fm1_irq_critical_enter(void *context)
{
    (void)context;
    fm1_irq_off();
    return 0u;
}

static void s760_fm1_irq_critical_exit(void *context, uint32_t state)
{
    (void)context;
    (void)state;
    fm1_irq_on();
}

#endif
