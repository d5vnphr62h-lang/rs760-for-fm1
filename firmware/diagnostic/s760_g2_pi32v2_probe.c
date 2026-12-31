/*
 * S-760 G2 PI32v2 diagnostic-only probe.
 *
 * This is a separate firmware entry, not included by the production app.
 * It deliberately does not include Dinghy platform.c: that file performs
 * flash/OTA and settings work during startup. This entry initializes only
 * TIMER4, ALNK0, TIMER5 and the interrupt vectors needed by the probe.
 *
 * Compile/link evidence only. Do not flash or execute without a separate
 * hardware-test authorization and an approved audio deadline/rollback plan.
 */
#include <stdint.h>
#include "fm1_irq.h"
#include "fm1_time.h"
#include "fm1_audio.h"
#include "fm1_timer.h"
#include "fm1_guard.h"
#include "s760_page_pipeline_ready.h"

#define PROBE_HALF_FRAMES 256u
#define PROBE_HALF_WORDS (PROBE_HALF_FRAMES * 2u)
#define PROBE_STARTUP_CLOSED_TICKS (10u * 1000u * FM1_TICKS_PER_US)
#define PROBE_MAX_MASK_TICKS (1000u * FM1_TICKS_PER_US)

extern void isr_alnk0(void);
extern void isr_timer5(void);

static int32_t probe_audio_buffer[2u * PROBE_HALF_WORDS] __attribute__((aligned(4)));
static s760_page_pipeline_ready_t probe_ready_gate;
static volatile uint8_t probe_irq1_entry_count;
static volatile uint32_t probe_timer_entries;
static volatile uint32_t probe_timer_during_audio;
static volatile uint32_t probe_closed_gate_entries;
static volatile uint32_t probe_post_gate_entries;
static volatile uint32_t probe_post_gate_bad_sentinel;
static volatile uint8_t probe_audio_depth;
static volatile uint32_t probe_shared8_invalid;
static volatile uint32_t probe_shared32_invalid;
static volatile uint8_t probe_shared8;
static volatile uint32_t probe_shared32 __attribute__((aligned(4)));
static volatile uint32_t probe_ready_sentinel __attribute__((aligned(4)));
static volatile uint32_t probe_irq1_pending_before_mask;
static volatile uint32_t probe_irq1_pending_masked;
static volatile uint32_t probe_irq1_pending_after_restore;
static volatile uint32_t probe_irq1_audio_entries_after_restore;
static volatile uint32_t probe_irq1_entries_before_mask;
static volatile uint32_t probe_irq1_entries_during_mask;
static volatile uint32_t probe_irq1_entries_after_restore;
static volatile uint32_t probe_irq1_last_mask_ticks;
static volatile uint32_t probe_irq1_runs;

static void app_audio(int32_t *out, uint32_t frames);
static void app_main(void);

/* The IRQ HAL's fatal path requires an application callback. A diagnostic
 * fault stops here; it does not touch storage, reboot metadata or flash. */
static void fm1_fault(const fm1_crash_t *crash)
{
    (void)crash;
    for (;;) {
        __asm__ volatile ("nop");
    }
}

void fm1_timer5_irq(void)
{
    fm1_timer5_ack();
    probe_timer_entries++;
    if (probe_audio_depth != 0u)
        probe_timer_during_audio++;
}

void fm1_alnk0_irq(void)
{
    uint8_t pending = fm1_audio_pending();
    uint32_t i;
    fm1_audio_ack_aux(pending);
    if ((pending & FM1_AUDIO_HALF) == 0u)
        return;

    {
        int32_t *out = &probe_audio_buffer[fm1_audio_free_half() * PROBE_HALF_WORDS];
        for (i = 0u; i < PROBE_HALF_WORDS; ++i)
            out[i] = 0;
        app_audio(out, PROBE_HALF_FRAMES);
        fm1_audio_ack_half();
    }
}

static void app_audio(int32_t *out, uint32_t frames)
{
    uint32_t i;
    uint8_t shared8;
    uint32_t shared32;

    probe_audio_depth++;
    probe_irq1_entry_count++;

    /* The readiness observation is the first pipeline/application-state
     * access in the callback. The depth/entry counters above are diagnostic
     * instrumentation only and are not pipeline state. */
    if (!s760_page_pipeline_ready_isr(&probe_ready_gate)) {
        probe_closed_gate_entries++;
        for (i = 0u; i < frames * 2u; ++i)
            out[i] = 0;
        probe_audio_depth--;
        return;
    }

    probe_post_gate_entries++;
    if (probe_shared8 != 0x55u && probe_shared8 != 0xAAu)
        probe_shared8_invalid++;
    if (probe_shared32 != 0x5555AAAAu && probe_shared32 != 0xAAAA5555u)
        probe_shared32_invalid++;

    shared8 = (uint8_t)probe_shared8;
    shared32 = probe_shared32;
    if (shared8 != 0x55u && shared8 != 0xAAu)
        probe_shared8_invalid++;
    if (shared32 != 0x5555AAAAu && shared32 != 0xAAAA5555u)
        probe_shared32_invalid++;

    if (probe_ready_sentinel != 0x7600C0DEu)
        probe_post_gate_bad_sentinel++;

    for (i = 0u; i < frames * 2u; ++i)
        out[i] = 0;

    probe_audio_depth--;
}

/*
 * Callable but intentionally not invoked by app_main. The caller must supply
 * a non-zero TIMER4 tick count no greater than 1 ms. The 1 ms hard cap is a
 * probe safety bound, NOT an approved audio deadline. Target execution and
 * the chosen duration remain separately gated by owner authorization.
 */
__attribute__((used, noinline))
uint32_t s760_probe_irq1_mask_window(uint32_t mask_ticks)
{
    uint32_t start;
    uint32_t pending_before;
    uint32_t pending_during;
    uint32_t pending_after;
    uint32_t elapsed;
    uint32_t wait_start;
    uint8_t entries_before;
    uint8_t entries_during;
    uint8_t entries_after;

    if (mask_ticks == 0u || mask_ticks > PROBE_MAX_MASK_TICKS)
        return 0u;

    /* Snapshot before CLI. An ALNK0 callback in the narrow interval before
     * CLI takes effect makes the result conservatively fail rather than being
     * hidden by a post-CLI baseline snapshot. */
    entries_before = probe_irq1_entry_count;
    fm1_irq_off();
    start = fm1_ticks();
    pending_before = (uint32_t)(fm1_audio_pending() & FM1_AUDIO_HALF);
    while ((uint32_t)(fm1_ticks() - start) < mask_ticks)
        ;
    elapsed = (uint32_t)(fm1_ticks() - start);
    pending_during = (uint32_t)(fm1_audio_pending() & FM1_AUDIO_HALF);
    entries_during = probe_irq1_entry_count;
    fm1_irq_on();

    /* Give a deferred pending event a bounded interval to reach app_audio. */
    wait_start = fm1_ticks();
    while (probe_irq1_entry_count == entries_during &&
           (uint32_t)(fm1_ticks() - wait_start) < PROBE_MAX_MASK_TICKS)
        ;
    entries_after = probe_irq1_entry_count;
    pending_after = (uint32_t)(fm1_audio_pending() & FM1_AUDIO_HALF);

    probe_irq1_pending_before_mask = pending_before;
    probe_irq1_pending_masked = pending_during;
    probe_irq1_pending_after_restore = pending_after;
    probe_irq1_entries_before_mask = entries_before;
    probe_irq1_entries_during_mask = entries_during;
    probe_irq1_entries_after_restore = entries_after;
    probe_irq1_audio_entries_after_restore = (uint8_t)(entries_after - entries_during);
    probe_irq1_last_mask_ticks = elapsed;
    probe_irq1_runs++;

    return (pending_before == 0u &&
            pending_during != 0u &&
            entries_before == entries_during &&
            entries_after != entries_during) ? 1u : 0u;
}

static void probe_copy_runtime_sections(void)
{
    extern uint32_t _data_start[], _data_end[], _data_load[];
    extern uint32_t _bss_start[], _bss_end[];
    extern uint32_t _pool_start[], _pool_end[];
    extern uint32_t _rt_start[], _rt_end[], _rt_load[];
    uint32_t *src;
    uint32_t *dst;

    for (src = _data_load, dst = _data_start; dst < _data_end; ++src, ++dst)
        *dst = *src;
    for (src = _rt_load, dst = _rt_start; dst < _rt_end; ++src, ++dst)
        *dst = *src;
    for (dst = _bss_start; dst < _bss_end; ++dst)
        *dst = 0u;
    for (dst = _pool_start; dst < _pool_end; ++dst)
        *dst = 0u;
}

void fm1_cstart(void)
{
    probe_copy_runtime_sections();
    fm1_time_init();
    fm1_irq_init();

    /* Only the two interrupt sources required by this isolated probe are
     * attached. No platform.c, storage, OTA, settings or flash APIs are used. */
    fm1_audio_init(probe_audio_buffer, PROBE_HALF_WORDS, isr_alnk0, 3u);
    fm1_timer5_start(isr_timer5, 4u);
    fm1_guard_lock_top();
    fm1_irq_enable_all();

    app_main();
    for (;;) {
        __asm__ volatile ("nop");
    }
}

static void app_main(void)
{
    uint32_t phase = 0u;

    /* Keep the publication gate closed for a bounded startup observation
     * window. This is intended to stimulate early ALNK0 entries when executed;
     * compile/link alone cannot establish that the event occurred. */
    fm1_delay_us(PROBE_STARTUP_CLOSED_TICKS / FM1_TICKS_PER_US);

    probe_ready_sentinel = 0x7600C0DEu;
    probe_shared8 = 0x55u;
    probe_shared32 = 0x5555AAAAu;
    (void)s760_page_pipeline_publish_ready(&probe_ready_gate);

    for (;;) {
        if ((phase++ & 1u) == 0u) {
            probe_shared8 = 0xAAu;
            probe_shared32 = 0xAAAA5555u;
        } else {
            probe_shared8 = 0x55u;
            probe_shared32 = 0x5555AAAAu;
        }
    }
}
