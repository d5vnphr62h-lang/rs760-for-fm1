/*
 * S-760 G2 isolated PI32v2 interrupt/publication diagnostic.
 *
 * Diagnostic-only entry point. It is not the production S-760 application.
 * It has no storage calls, flash writes, page-cache/queue calls, or PCM engine.
 *
 * This file is compiled and linked for static inspection only. Do not execute
 * it on hardware until the owner separately authorizes the target test.
 */
#include <stdint.h>
#include "fm1_time.h"
#include "fm1_irq.h"
#include "fm1_audio.h"
#include "fm1_timer.h"

#define PROBE_AUDIO_HALF_WORDS 512u
#define PROBE_MASK_TICKS       160000u /* 6.67 ms; intentionally diagnostic */
#define PROBE_HOLD_ALNK_TICKS    7200u /* 300 us */
#define PROBE_HOLD_TIMER_TICKS 168000u /* 7 ms; intentionally diagnostic */
#define PROBE_UNMASK_WAIT_TICKS  24000u /* 1 ms */
#define PROBE_MEM_STRESS_ITERS  200000u

extern void isr_alnk0(void);
extern void isr_timer5(void);

static int32_t probe_audio_buffer[2u * PROBE_AUDIO_HALF_WORDS]
    __attribute__((aligned(4)));

/*
 * All results are fixed-size volatile state for debugger inspection. The
 * 8-bit and 32-bit test objects are naturally aligned and live in .bss.
 */
static volatile uint8_t probe_ready;
static volatile uint8_t probe_in_alnk;
static volatile uint8_t probe_in_timer;
static volatile uint8_t probe_hold_alnk_once;
static volatile uint8_t probe_hold_timer_once;
static volatile uint8_t probe_shared8;
static volatile uint32_t probe_shared32 __attribute__((aligned(4)));
static volatile uint8_t probe_main_to_isr8;
static volatile uint32_t probe_main_to_isr32 __attribute__((aligned(4)));

static volatile uint32_t probe_alnk_entries;
static volatile uint32_t probe_timer_entries;
static volatile uint32_t probe_early_alnk_entries;
static volatile uint32_t probe_early_timer_entries;
static volatile uint32_t probe_alnk_cbody_overlap;
static volatile uint32_t probe_timer_cbody_overlap;
static volatile uint8_t probe_alnk_pending_before_unmask;
static volatile uint32_t probe_alnk_entries_after_unmask;
static volatile uint32_t probe_mask_elapsed_ticks;
static volatile uint32_t probe_max_alnk_ticks;
static volatile uint32_t probe_max_timer_ticks;
static volatile uint32_t probe_shared8_observed;
static volatile uint32_t probe_shared32_observed;
static volatile uint32_t probe_invalid8_alnk;
static volatile uint32_t probe_invalid32_alnk;
static volatile uint32_t probe_invalid8_timer;
static volatile uint32_t probe_invalid32_timer;
static volatile uint32_t probe_mem_samples_alnk;
static volatile uint32_t probe_mem_samples_timer;
static volatile uint32_t probe_mem_stress_completed;
static volatile uint32_t probe_done;

static void probe_spin_ticks(uint32_t ticks)
{
    uint32_t start = fm1_ticks();
    while ((uint32_t)(fm1_ticks() - start) < ticks)
        ;
}

void fm1_alnk0_irq(void)
{
    uint32_t start;
    uint8_t pending;

    /* Mark C-handler entry before any other handler bookkeeping. */
    probe_in_alnk = 1u;
    start = fm1_ticks();

    /* Gate is the first application-state access. Early audio events are
       acknowledged and serviced, but no diagnostic shared-state is touched. */
    if (!probe_ready) {
        probe_early_alnk_entries++;
        pending = fm1_audio_pending();
        fm1_audio_ack_aux(pending);
        if (pending & FM1_AUDIO_HALF) {
            uint32_t i;
            int32_t *half = &probe_audio_buffer[
                fm1_audio_free_half() * PROBE_AUDIO_HALF_WORDS];
            for (i = 0; i < PROBE_AUDIO_HALF_WORDS; ++i)
                half[i] = 0;
            fm1_audio_ack_half();
        }
        probe_in_alnk = 0u;
        return;
    }

    if (probe_in_timer)
        probe_alnk_cbody_overlap++;

    probe_alnk_entries++;
    probe_shared8 = (uint8_t)probe_alnk_entries;
    probe_shared32 = 0xA5000000u | (probe_alnk_entries & 0x00FFFFFFu);
    {
        uint8_t v8 = probe_main_to_isr8;
        uint32_t v32 = probe_main_to_isr32;
        if (v8 != 0x55u && v8 != 0xAAu) probe_invalid8_alnk++;
        if (v32 != 0xAAAAAAAAu && v32 != 0x55555555u) probe_invalid32_alnk++;
        probe_mem_samples_alnk++;
    }

    pending = fm1_audio_pending();
    fm1_audio_ack_aux(pending);
    if (pending & FM1_AUDIO_HALF) {
        uint32_t i;
        int32_t *half = &probe_audio_buffer[
            fm1_audio_free_half() * PROBE_AUDIO_HALF_WORDS];
        for (i = 0; i < PROBE_AUDIO_HALF_WORDS; ++i)
            half[i] = 0;
        fm1_audio_ack_half();
    }

    if (probe_hold_alnk_once) {
        probe_hold_alnk_once = 0u;
        probe_spin_ticks(PROBE_HOLD_ALNK_TICKS);
    }

    {
        uint32_t elapsed = fm1_ticks() - start;
        if (elapsed > probe_max_alnk_ticks)
            probe_max_alnk_ticks = elapsed;
    }
    probe_in_alnk = 0u;
}

void fm1_timer5_irq(void)
{
    uint32_t start;

    /* Mark C-handler entry before acknowledging or sampling shared state. */
    probe_in_timer = 1u;
    start = fm1_ticks();
    fm1_timer5_ack();
    if (!probe_ready) {
        probe_early_timer_entries++;
        probe_in_timer = 0u;
        return;
    }
    if (probe_in_alnk)
        probe_timer_cbody_overlap++;

    probe_timer_entries++;
    probe_shared8 = (uint8_t)probe_timer_entries;
    probe_shared32 = 0x5A000000u | (probe_timer_entries & 0x00FFFFFFu);
    {
        uint8_t v8 = probe_main_to_isr8;
        uint32_t v32 = probe_main_to_isr32;
        if (v8 != 0x55u && v8 != 0xAAu) probe_invalid8_timer++;
        if (v32 != 0xAAAAAAAAu && v32 != 0x55555555u) probe_invalid32_timer++;
        probe_mem_samples_timer++;
    }

    if (probe_hold_timer_once) {
        probe_hold_timer_once = 0u;
        probe_spin_ticks(PROBE_HOLD_TIMER_TICKS);
    }

    {
        uint32_t elapsed = fm1_ticks() - start;
        if (elapsed > probe_max_timer_ticks)
            probe_max_timer_ticks = elapsed;
    }
    probe_in_timer = 0u;
}

/* Required by fm1_irq.h's fatal-vector path. No LCD, reset or storage use. */
static void fm1_fault(const fm1_crash_t *crash)
{
    (void)crash;
    fm1_irq_off();
    for (;;)
        ;
}

static void probe_app_main(void)
{
    uint32_t start;
    uint32_t alnk_before;

    /*
     * The audio peripheral is already enabled by fm1_cstart(), but global
     * interrupt delivery is enabled immediately before this function. Any
     * ALNK0 entry before this store is counted as an early entry.
     */
    probe_ready = 1u;

    /* IRQ-1: mask longer than one nominal 256-frame audio half. */
    alnk_before = probe_alnk_entries;
    fm1_irq_off();
    start = fm1_ticks();
    while ((uint32_t)(fm1_ticks() - start) < PROBE_MASK_TICKS)
        ;
    probe_mask_elapsed_ticks = fm1_ticks() - start;
    probe_alnk_pending_before_unmask = fm1_audio_pending();
    fm1_irq_on();
    start = fm1_ticks();
    while (probe_alnk_entries == alnk_before &&
           (uint32_t)(fm1_ticks() - start) < PROBE_UNMASK_WAIT_TICKS)
        ;
    probe_alnk_entries_after_unmask = probe_alnk_entries - alnk_before;

    /* IRQ-2A: hold ALNK0 long enough to make TIMER5 pending. */
    probe_hold_alnk_once = 1u;
    while (probe_hold_alnk_once)
        ;

    /* IRQ-2B: hold TIMER5 across an expected ALNK0 DMA half event. */
    probe_hold_timer_once = 1u;
    while (probe_hold_timer_once)
        ;

    /*
     * MEM-1: interrupt handlers sample main-loop-owned aligned byte/word
     * objects while this bounded loop alternates two legal signatures.
     * Invalid/torn values are counted. The reverse-direction ISR-to-main
     * snapshot and emitted assembly are retained separately.
     */
    probe_main_to_isr8 = 0x55u;
    probe_main_to_isr32 = 0xAAAAAAAAu;
    {
        uint32_t i;
        for (i = 0; i < PROBE_MEM_STRESS_ITERS; ++i) {
            if (i & 1u) {
                probe_main_to_isr8 = 0xAAu;
                probe_main_to_isr32 = 0x55555555u;
            } else {
                probe_main_to_isr8 = 0x55u;
                probe_main_to_isr32 = 0xAAAAAAAAu;
            }
        }
    }
    probe_spin_ticks(240000u); /* allow at least one audio half and many TIMER5 samples */
    probe_mem_stress_completed = 1u;
    probe_shared8_observed = probe_shared8;
    probe_shared32_observed = probe_shared32;
    probe_done = 1u;

    for (;;)
        ;
}

void fm1_cstart(void)
{
    extern uint32_t _data_start[], _data_end[], _data_load[];
    extern uint32_t _bss_start[], _bss_end[];
    uint32_t *src;
    uint32_t *dst;

    /* Minimal C runtime setup for this diagnostic image. */
    for (src = _data_load, dst = _data_start; dst < _data_end; ++src, ++dst)
        *dst = *src;
    for (dst = _bss_start; dst < _bss_end; ++dst)
        *dst = 0u;

    fm1_time_init();
    fm1_irq_init();

    /* No flash, boot metadata, storage or production app initialization. */
    fm1_audio_init(probe_audio_buffer, PROBE_AUDIO_HALF_WORDS, isr_alnk0, 3u);
    fm1_timer5_start(isr_timer5, 4u);
    fm1_irq_enable_all();

    /* Deliberately leave the publication gate closed for one audio-half span. */
    probe_spin_ticks(PROBE_MASK_TICKS);
    probe_app_main();
}
