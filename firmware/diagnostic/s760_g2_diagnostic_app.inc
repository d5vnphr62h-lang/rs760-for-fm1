/*
 * S-760 G2 diagnostic application layer for the pinned Dinghy FM-1 platform.
 * Included by firmware/src/dinghy.c only when S760_DIAGNOSTIC_APP is defined.
 * The platform retains sole ownership of startup, audio/TIMER5 ISRs, buffers,
 * USB, OTA, watchdog and the physical display driver.
 */
#include "../common/s760_page_pipeline_ready.c"

static void app_idle(void) { /* no MIDI/UI work while the LCD DMA is active */ }
static void clock_rt(uint32_t st) { (void)st; }

static s760_page_pipeline_ready_t s760_ready_gate;
static volatile uint32_t s760_early_audio;
static volatile uint32_t s760_open_audio;
static volatile uint32_t s760_bad_sentinel;
static volatile uint32_t s760_bad_shared8;
static volatile uint32_t s760_bad_shared32;
static volatile uint32_t s760_audio_calls;
static volatile uint8_t s760_shared8;
static volatile uint32_t s760_shared32 __attribute__((aligned(4)));
static volatile uint32_t s760_sentinel;
static uint32_t s760_screen_ms;

extern volatile uint32_t s760_diag_timer5_entries;
extern volatile uint32_t s760_diag_timer5_during_audio;

static void s760_hex32(char *out, uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    uint32_t i;
    for (i = 0u; i < 8u; ++i)
        out[i] = digits[(value >> (28u - 4u * i)) & 15u];
    out[8] = '\0';
}

static void s760_line(uint32_t y, const char *label, uint32_t value)
{
    char line[25];
    uint32_t i = 0u;
    while (label[i] != '\0' && i < 11u) {
        line[i] = label[i];
        ++i;
    }
    line[i++] = ' ';
    s760_hex32(&line[i], value);
    draw_text_box(0u, y, 240u, &FONT_S, line, C_WHITE, 0);
}

static void s760_screen_update(void)
{
    if ((uint32_t)(fm1_ms - s760_screen_ms) < 250u)
        return;
    s760_screen_ms = fm1_ms;

    lcd_fill(0u, 0u, 240u, 240u, C_BLACK);
    draw_text_box(0u, 0u, 240u, &FONT_S, "S760 G2 DIAGNOSTIC", C_WHITE, 1);
    s760_line(20u, "EARLY GATE", s760_early_audio);
    s760_line(36u, "OPEN GATE", s760_open_audio);
    s760_line(52u, "BAD SENTINEL", s760_bad_sentinel);
    s760_line(68u, "BAD SHARED8", s760_bad_shared8);
    s760_line(84u, "BAD SHARED32", s760_bad_shared32);
    s760_line(100u, "AUDIO CALLS", s760_audio_calls);
    s760_line(116u, "TIMER5 TOTAL", s760_diag_timer5_entries);
    s760_line(132u, "TIMER5 AUDIO", s760_diag_timer5_during_audio);
    s760_line(148u, "READY", s760_ready_gate.ready);
    draw_text_box(0u, 172u, 240u, &FONT_S, "AUDIO OUTPUT: SILENT", C_WHITE, 1);
    draw_text_box(0u, 192u, 240u, &FONT_S, "IRQ1 MASK TEST: NOT RUN", C_WHITE, 1);
}

static void app_audio(int32_t *out, uint32_t frames)
{
    uint32_t i;
    uint8_t v8;
    uint32_t v32;

    s760_audio_calls++;
    if (!s760_page_pipeline_ready_isr(&s760_ready_gate)) {
        s760_early_audio++;
        for (i = 0u; i < frames * 2u; ++i)
            out[i] = 0;
        return;
    }

    s760_open_audio++;
    if (s760_sentinel != 0x7600C0DEu)
        s760_bad_sentinel++;
    v8 = s760_shared8;
    v32 = s760_shared32;
    if (v8 != 0x55u && v8 != 0xAAu)
        s760_bad_shared8++;
    if (v32 != 0x5555AAAAu && v32 != 0xAAAA5555u)
        s760_bad_shared32++;

    /* The platform owns the output buffer and output path; this app is silent. */
    for (i = 0u; i < frames * 2u; ++i)
        out[i] = 0;
}

static void app_main(void)
{
    uint32_t published = 0u;
    uint32_t phase = 0u;

    draw_text_box(0u, 0u, 240u, &FONT_S, "S760 G2 DIAGNOSTIC", C_WHITE, 1);

    for (;;) {
        /* Keep platform watchdog, USB, OTA protocol and input service alive. */
        platform_poll();

        if (!published && fm1_ms >= 5000u) {
            /* The gate is still closed during the first five seconds of audio IRQs. */
            s760_sentinel = 0x7600C0DEu;
            s760_shared8 = 0x55u;
            s760_shared32 = 0x5555AAAAu;
            published = (uint32_t)s760_page_pipeline_publish_ready(&s760_ready_gate);
        }

        if (published) {
            if ((fm1_ms & 1u) == 0u) {
                s760_shared8 = 0xAAu;
                s760_shared32 = 0xAAAA5555u;
            } else {
                s760_shared8 = 0x55u;
                s760_shared32 = 0x5555AAAAu;
            }
        }

        /* No IRQ masking experiment is called from this application. */
        phase++;
        (void)phase;
        s760_screen_update();
    }
}
