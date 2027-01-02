/*
 * S-760 G2 PI32v2 diagnostic-only probe.
 *
 * Separate diagnostic entry. It does not include Dinghy platform.c and does
 * not link storage, OTA, settings or persistent flash operations. The pinned
 * Dinghy LCD driver is included only to provide a read-only diagnostic screen.
 *
 * Compile/link evidence only. Do not flash or execute without separate owner
 * authorization, a muted-output setup, an approved audio deadline and rollback.
 */
#include <stdint.h>
#include "fm1_irq.h"
#include "fm1_time.h"
#include "fm1_audio.h"
#include "fm1_timer.h"
#include "fm1_guard.h"
#include "s760_page_pipeline_ready.h"

/* Use the FM-1 panel path from the exact pinned Dinghy revision. These source
 * files are fetched by the CI workflow, not copied into the Roland repository.
 * Keep all LCD calls in main context; never draw from either interrupt handler. */
#define BOARD_SMK37 0
#include "fm1_lcd_hw.h"
#include "lcd.c"
#define CV_MAX (240u * 16u)
#include "gfx.c"

#define PROBE_HALF_FRAMES 256u
#define PROBE_HALF_WORDS (PROBE_HALF_FRAMES * 2u)
#define PROBE_STARTUP_CLOSED_TICKS (10u * 1000u * FM1_TICKS_PER_US)
#define PROBE_MAX_MASK_TICKS (1000u * FM1_TICKS_PER_US)
#define PROBE_SCREEN_REFRESH_TICKS (250u * 1000u * FM1_TICKS_PER_US)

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
static volatile uint32_t probe_irq1_last_result;
static uint32_t probe_screen_last_ticks;

static void app_audio(int32_t *out, uint32_t frames);
static void app_main(void);

static void probe_hex32(char *out, uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    uint32_t i;
    for (i = 0u; i < 8u; ++i)
        out[i] = digits[(value >> (28u - 4u * i)) & 15u];
    out[8] = '\0';
}

static void probe_screen_line(uint32_t y, const char *label, uint32_t value)
{
    char line[25];
    uint32_t i = 0u;
    while (label[i] != '\0' && i < 11u) {
        line[i] = label[i];
        ++i;
    }
    line[i++] = ' ';
    probe_hex32(&line[i], value);
    draw_text_box(0u, y, 240u, &FONT_S, line, C_WHITE, 0);
}

static void probe_hex24(char *out, uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    uint32_t i;
    for (i = 0u; i < 6u; ++i)
        out[i] = digits[(value >> (20u - 4u * i)) & 15u];
    out[6] = '\0';
}

static void probe_screen_line3(uint32_t y, const char *label,
                               uint32_t a, uint32_t b, uint32_t c)
{
    char line[32];
    uint32_t i = 0u;
    while (label[i] != '\0' && i < 5u) {
        line[i] = label[i];
        ++i;
    }
    line[i++] = ' ';
    probe_hex24(&line[i], a); i += 6u;
    line[i++] = '/';
    probe_hex24(&line[i], b); i += 6u;
    line[i++] = '/';
    probe_hex24(&line[i], c);
    draw_text_box(0u, y, 240u, &FONT_S, line, C_WHITE, 0);
}

static void probe_screen_update(void)
{
    uint32_t y = 16u;
    uint32_t now = fm1_ticks();
    if ((uint32_t)(now - probe_screen_last_ticks) < PROBE_SCREEN_REFRESH_TICKS)
        return;
    probe_screen_last_ticks = now;

    probe_screen_line(y, "EARLY ALNK0", probe_closed_gate_entries); y += 16u;
    probe_screen_line(y, "OPEN GATE", probe_post_gate_entries); y += 16u;
    probe_screen_line(y, "BAD SENTINEL", probe_post_gate_bad_sentinel); y += 16u;
    probe_screen_line3(y, "PEND", probe_irq1_pending_before_mask,
                       probe_irq1_pending_masked, probe_irq1_pending_after_restore); y += 16u;
    probe_screen_line3(y, "ENTRY", probe_irq1_entries_before_mask,
                       probe_irq1_entries_during_mask, probe_irq1_entries_after_restore); y += 16u;
    probe_screen_line(y, "TIMER5 TOTAL", probe_timer_entries); y += 16u;
    probe_screen_line(y, "TIMER5 AUDIO", probe_timer_during_audio); y += 16u;
    probe_screen_line(y, "8BIT INVALID", probe_shared8_invalid); y += 16u;
    probe_screen_line(y, "32BIT INVALID", probe_shared32_invalid); y += 16u;
    probe_screen_line(y, "MASK RUNS", probe_irq1_runs); y += 16u;
    probe_screen_line(y, "MASK TICKS", probe_irq1_last_mask_ticks); y += 16u;
    if (probe_irq1_runs == 0u)
        draw_text_box(0u, y, 240u, &FONT_S, "IRQ1: NOT RUN", C_WHITE, 0);
    else if (probe_irq1_last_result == 1u)
        draw_text_box(0u, y, 240u, &FONT_S, "IRQ1: PASS", C_WHITE, 0);
    else if (probe_irq1_last_result == 3u)
        draw_text_box(0u, y, 240u, &FONT_S, "IRQ1: INCONCLUSIVE", C_WHITE, 0);
    else
        draw_text_box(0u, y, 240u, &FONT_S, "IRQ1: FAIL", C_WHITE, 0);
    y += 16u;
    probe_screen_line(y, "READY", probe_ready_gate.ready);
    y += 16u;
    if (probe_closed_gate_entries != 0u)
        draw_text_box(0u, y, 240u, &FONT_S, "PUB1: EARLY IRQ SEEN", C_WHITE, 0);
    else
        draw_text_box(0u, y, 240u, &FONT_S, "PUB1: NO EARLY IRQ", C_WHITE, 0);
}

static void fm1_fault(const fm1_crash_t *crash)
{
    (void)crash;
    for (;;) __asm__ volatile ("nop");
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

    /* The gate observation is the first G2/application-state access. */
    if (!s760_page_pipeline_ready_isr(&probe_ready_gate)) {
        probe_closed_gate_entries++;
        for (i = 0u; i < frames * 2u; ++i) out[i] = 0;
        probe_audio_depth--;
        return;
    }

    probe_post_gate_entries++;
    if (probe_shared8 != 0x55u && probe_shared8 != 0xAAu) probe_shared8_invalid++;
    if (probe_shared32 != 0x5555AAAAu && probe_shared32 != 0xAAAA5555u) probe_shared32_invalid++;
    shared8 = (uint8_t)probe_shared8;
    shared32 = probe_shared32;
    if (shared8 != 0x55u && shared8 != 0xAAu) probe_shared8_invalid++;
    if (shared32 != 0x5555AAAAu && shared32 != 0xAAAA5555u) probe_shared32_invalid++;
    if (probe_ready_sentinel != 0x7600C0DEu) probe_post_gate_bad_sentinel++;

    for (i = 0u; i < frames * 2u; ++i) out[i] = 0;
    probe_audio_depth--;
}

/* Callable, retained, but intentionally not invoked by app_main. */
__attribute__((used, noinline))
uint32_t s760_probe_irq1_mask_window(uint32_t mask_ticks)
{
    uint32_t start, pending_before, pending_during, pending_after;
    uint32_t elapsed, wait_start;
    uint8_t entries_before, entries_during, entries_after;
    uint32_t passed;

    if (mask_ticks == 0u || mask_ticks > PROBE_MAX_MASK_TICKS)
        return 0u;

    entries_before = probe_irq1_entry_count;
    fm1_irq_off();
    start = fm1_ticks();
    pending_before = (uint32_t)(fm1_audio_pending() & FM1_AUDIO_HALF);
    while ((uint32_t)(fm1_ticks() - start) < mask_ticks) ;
    elapsed = (uint32_t)(fm1_ticks() - start);
    pending_during = (uint32_t)(fm1_audio_pending() & FM1_AUDIO_HALF);
    entries_during = probe_irq1_entry_count;
    fm1_irq_on();

    wait_start = fm1_ticks();
    while (probe_irq1_entry_count == entries_during &&
           (uint32_t)(fm1_ticks() - wait_start) < PROBE_MAX_MASK_TICKS) ;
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

    passed = pending_before == 0u && pending_during != 0u &&
             entries_before == entries_during && entries_after != entries_during;
    probe_irq1_last_result = passed ? 1u : (pending_during == 0u ? 3u : 2u);
    return passed;
}

static void probe_copy_runtime_sections(void)
{
    extern uint32_t _data_start[], _data_end[], _data_load[];
    extern uint32_t _bss_start[], _bss_end[];
    extern uint32_t _pool_start[], _pool_end[];
    extern uint32_t _rt_start[], _rt_end[], _rt_load[];
    uint32_t *src, *dst;
    for (src = _data_load, dst = _data_start; dst < _data_end; ++src, ++dst) *dst = *src;
    for (src = _rt_load, dst = _rt_start; dst < _rt_end; ++src, ++dst) *dst = *src;
    for (dst = _bss_start; dst < _bss_end; ++dst) *dst = 0u;
    for (dst = _pool_start; dst < _pool_end; ++dst) *dst = 0u;
}

void fm1_cstart(void)
{
    probe_copy_runtime_sections();
    fm1_time_init();
    fm1_irq_init();

    /* Initialize the display before enabling audio/timer interrupts. */
    lcd_init();
    lcd_fill(0u, 0u, 240u, 240u, C_BLACK);
    draw_text_box(0u, 0u, 240u, &FONT_S, "S760 G2 DIAGNOSTIC", C_WHITE, 1);

    fm1_audio_init(probe_audio_buffer, PROBE_HALF_WORDS, isr_alnk0, 3u);
    fm1_timer5_start(isr_timer5, 4u);
    fm1_guard_lock_top();
    fm1_irq_enable_all();

    app_main();
    for (;;) __asm__ volatile ("nop");
}

static void app_main(void)
{
    uint32_t phase = 0u;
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
        probe_screen_update();
    }
}
