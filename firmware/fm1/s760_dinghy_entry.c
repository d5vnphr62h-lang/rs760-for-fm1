/*
 * Roland S-760 application entry for the pinned Dinghy 0.6.1 platform.
 *
 * Build this translation unit from the Dinghy firmware/src include context:
 *   -DS760_DINGHY_PLATFORM_SOURCE='"platform.c"'
 *   -I<path-to-this-repository>/firmware/fm1
 *
 * The upstream platform source remains external; do not copy it into this repo.
 * The selected platform.c must be Dinghy commit
 * 14cda7a85d867d9fce7fdc1359b811866cad360e.
 */
#ifndef S760_DINGHY_PLATFORM_SOURCE
#error "Define S760_DINGHY_PLATFORM_SOURCE to the selected Dinghy platform.c"
#endif

/*
 * Pin the fork-specific storage identity before platform.c includes store.h.
 * The packer uses the same value; a mismatch would make every S-760 slot
 * appear to have the wrong outer magic even though its CRC and payload were
 * otherwise valid. Reject an externally supplied conflicting value.
 */
#ifndef STORE_MAGIC
#define STORE_MAGIC 0x30363753u /* "S760" */
#elif STORE_MAGIC != 0x30363753u
#error "S-760 STORE_MAGIC must match tools/s760_sample_pack.py (0x30363753)"
#endif

static void s760_lcd_idle_hook(void);
#define LCD_IDLE s760_lcd_idle_hook

/* platform.c owns the FM-1 HAL, interrupt, MIDI, audio and storage APIs.
 * It declares app_audio/app_main, which the S-760 app defines below. */
#include S760_DINGHY_PLATFORM_SOURCE

/* Export only the IRQ boundary needed by the separately compiled page cache.
 * Keep fm1_irq.h and its fault/crash definitions inside this platform TU. */
void s760_page_cache_irq_lock(void)
{
    fm1_irq_off();
}

void s760_page_cache_irq_unlock(void)
{
    fm1_irq_on();
}

/* This is the only application body: do not also compile Dinghy's demo
 * app_audio/app_main or include the kit demo application. */
#include "s760_fm1_app.c"

/* Dinghy calls LCD_IDLE while its display DMA is active. The app-side guard
 * is set only around s760_draw(), never around platform/recovery screens.
 * Drain the existing MIDI ring; do not draw, poll the platform, or echo MIDI. */
static void s760_lcd_idle_hook(void)
{
    if (s760_lcd_idle_allowed())
        s760_midi_drain();
}
