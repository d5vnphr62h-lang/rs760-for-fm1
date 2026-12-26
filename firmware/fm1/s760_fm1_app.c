/*
 * Roland S-760 / FM-1 — first firmware UI and MIDI-control slice.
 *
 * Integration target: the Dinghy/Felucca-family FM-1 application contract
 * documented in the FM-1 community API reference. This file is an app layer,
 * not a complete firmware image and not a sample playback engine.
 *
 * The 27-note keyboard always emits musical MIDI notes. No key is borrowed
 * for navigation. Local PCM note commands cross a bounded SPSC queue; only
 * the audio ISR mutates the portable PCM engine.
 *
 * Platform API used here: fm1_in, fm1_input_edges,
 * fm1_enc_take, fm1_led_key, KEY_LED, lcd_fill, draw_text_box, FONT_S,
 * FONT_L, RGB, C_BLACK, C_WHITE, midi_get, midi_send, platform_poll,
 * settings_load, settings_save, fm1_ms.
 */
#include <stdint.h>
#include <stddef.h>
#include "../common/s760_key_state.h"
#include "../common/s760_pcm.h"
#include "../common/s760_pcm_queue.h"
#include "../common/s760_sample_bank.h"
#include "../common/s760_sample_load_request.h"

#ifndef S760_BACKUP_POLL
#define S760_BACKUP_POLL() 0
#endif

/* The platform header/source is supplied by the selected FM-1 base firmware.
 * In a Dinghy-style single-translation-unit build, include platform.c before
 * this file, or compile this file after including the platform declarations.
 */

#define S760_BG       RGB(7, 19, 13)
#define S760_PANEL    RGB(17, 20, 18)
#define S760_GREEN    RGB(168, 201, 160)
#define S760_BRIGHT   RGB(213, 232, 201)
#define S760_DIM      RGB(100, 131, 106)
#define S760_GRID     RGB(41, 67, 50)
#define S760_AMBER    RGB(214, 182, 108)
#define S760_RED      RGB(217, 130, 120)
#define S760_WHITE    RGB(224, 227, 220)

#define S760_PARTS          32u
#define S760_PATCHES        128u
#define S760_PARTIALS_CAP     8u /* bounded scaffold; S-760 reference: 255 */
#define S760_SAMPLES_CAP      8u /* bounded scaffold; S-760 reference: 512 */
#define S760_KEYS            27u
#define S760_KEY_FIRST   53u /* F3 = MIDI note 53 */

enum s760_mode {
    S760_PERFORMANCE = 0,
    S760_PATCH,
    S760_PARTIAL,
    S760_SAMPLE,
    S760_DISK,
    S760_SYSTEM,
    S760_MODE_COUNT
};

typedef struct {
    uint8_t midi_channel; /* 0..15 */
    uint8_t patch_id;
    uint8_t output;
    uint8_t level;         /* 0..127 */
    int8_t pan;            /* -64..+63 */
    uint8_t enabled;
} s760_part_t;

typedef struct {
    uint16_t id;
    uint8_t partial_a, partial_b;
    uint8_t key_low, key_high;
    uint8_t velocity_low, velocity_high;
} s760_patch_t;

typedef struct {
    uint16_t id;
    uint16_t sample_id[4]; /* four mono slots; stereo-pair semantics later */
    uint8_t sample_count;
    uint8_t tvf_cutoff;    /* normalized UI value, not Hz */
    uint8_t tvf_resonance;
    uint8_t tva_level;
    uint8_t lfo_rate;
} s760_partial_t;

typedef struct {
    uint16_t id;
    uint32_t frames;
    uint32_t loop_start, loop_end;
    uint8_t root_key;
    int8_t fine_tune;
    uint8_t loop_enabled;
} s760_sample_t;

typedef struct {
    uint8_t mode;
    uint8_t selected_part;
    uint8_t selected_patch;
    uint8_t selected_partial;
    uint8_t selected_sample;
    uint8_t selected_field;
    int8_t octave;
    uint8_t dirty;          /* unsaved instrument/object edits */
    uint8_t settings_dirty; /* octave/selected-part settings only */
    uint8_t master_level;   /* UI default only; platform MASTER ADC owns gain */
    s760_part_t parts[S760_PARTS];
    s760_patch_t patches[1]; /* expand only after linker/RAM budget is measured */
    s760_partial_t partials[S760_PARTIALS_CAP];
    s760_sample_t samples[S760_SAMPLES_CAP];
    uint8_t partial_range_err;
    uint8_t save_requested;
    uint8_t save_failed;
} s760_state_t;

/* Persist only small user-editable settings. S-760 object data and sample
 * payloads will use a separate storage layer; never squeeze them into this. */
typedef struct {
    uint8_t magic;
    uint8_t version;
    uint8_t octave;
    uint8_t selected_part;
} s760_settings_t;

#define S760_SETTINGS_MAGIC   0x76u
#define S760_SETTINGS_VERSION 1u

static s760_state_t s760;

/* Static storage is zero-initialized before the first audio IRQ. The main
 * loop is the sole queue producer; app_audio() is the sole engine mutator. */
static s760_pcm_engine_t s760_pcm_engine;
static s760_pcm_queue_t s760_pcm_queue;
static s760_load_request_t s760_load_request;
/* Payload buffers belong in zero-init BSS, not the flash-backed .data image.
 * app_main() initializes ownership state before the first key can use a bank. */
static s760_sample_bank_manager_t s760_sample_banks;
static volatile uint8_t s760_pcm_engine_ready;
static uint8_t key_note[S760_KEYS];
static uint8_t key_channel[S760_KEYS];
static s760_key_state_t key_state;
static uint8_t last_rx_note = 0;
static uint8_t last_rx_channel = 0;
static uint8_t midi_rx_seen = 0;
static uint8_t screen_dirty = 1;
static volatile uint8_t s760_lcd_idle_active;

static const char *const mode_name[S760_MODE_COUNT] = {
    "PERFORMANCE", "PATCH", "PARTIAL", "SAMPLE", "DISK", "SYSTEM"
};

/* Bounded freestanding text builder: no stdio/varargs dependency. */
static size_t s760_text_begin(char *dst, size_t cap, const char *src)
{
    size_t n = 0u;
    if (!cap) return 0u;
    while (src[n] && n + 1u < cap) { dst[n] = src[n]; ++n; }
    dst[n] = '\0';
    return n;
}

static size_t s760_text_char(char *dst, size_t cap, size_t n, char ch)
{
    if (cap && n + 1u < cap) { dst[n++] = ch; dst[n] = '\0'; }
    return n;
}

static size_t s760_text_uint(char *dst, size_t cap, size_t n,
                             uint32_t value, uint8_t width)
{
    char digits[10];
    uint8_t count = 0u;
    do { digits[count++] = (char)('0' + (value % 10u)); value /= 10u; } while (value && count < 10u);
    while (count < width) digits[count++] = '0';
    while (count) n = s760_text_char(dst, cap, n, digits[--count]);
    return n;
}

static size_t s760_text_sint(char *dst, size_t cap, size_t n,
                             int32_t value, uint8_t width)
{
    uint32_t magnitude;
    if (value < 0) {
        n = s760_text_char(dst, cap, n, '-');
        magnitude = (uint32_t)(-(value + 1)) + 1u;
    } else {
        n = s760_text_char(dst, cap, n, '+');
        magnitude = (uint32_t)value;
    }
    return s760_text_uint(dst, cap, n, magnitude, width);
}

static void s760_zero(void *dst, size_t size)
{
    uint8_t *p = (uint8_t *)dst;
    while (size--) *p++ = 0u;
}

static void s760_defaults(void)
{
    uint32_t i;
    s760_zero(&s760, sizeof s760);
    s760.mode = S760_PERFORMANCE;
    s760.selected_part = 0;
    s760.selected_patch = 0;
    s760.selected_partial = 0;
    s760.selected_sample = 0;
    s760.master_level = 100;
    s760.octave = 0;
    for (i = 0; i < S760_PARTS; ++i) {
        s760.parts[i].midi_channel = (uint8_t)(i & 15u);
        s760.parts[i].patch_id = 0;
        s760.parts[i].output = 0;
        s760.parts[i].level = 100;
        s760.parts[i].pan = 0;
        s760.parts[i].enabled = (i == 0u);
    }
    s760.patches[0].id = 0;
    s760.patches[0].partial_a = 0;
    s760.patches[0].partial_b = 0;
    s760.patches[0].key_low = 0;
    s760.patches[0].key_high = 127;
    s760.patches[0].velocity_low = 1;
    s760.patches[0].velocity_high = 127;
    for (i = 0; i < S760_PARTIALS_CAP; ++i) {
        s760.partials[i].id = (uint16_t)i;
        s760.partials[i].sample_count = 0u;
        s760.partials[i].tvf_cutoff = 100u;
        s760.partials[i].tvf_resonance = 0u;
        s760.partials[i].tva_level = 100u;
        s760.partials[i].lfo_rate = 20u;
    }
    for (i = 0; i < S760_SAMPLES_CAP; ++i) {
        s760.samples[i].id = (uint16_t)i;
        s760.samples[i].root_key = 60u;
    }
}

static void s760_mark_dirty(void)
{
    s760.dirty = 1u;
    screen_dirty = 1u;
}

/* Read access fails closed for display. Write access never redirects an
 * invalid selection to Partial 0. */
static const s760_partial_t *s760_active_partial_ro(void)
{
    if (s760.selected_partial >= S760_PARTIALS_CAP) return NULL;
    return &s760.partials[s760.selected_partial];
}

static s760_partial_t *s760_active_partial_rw(void)
{
    if (s760.selected_partial >= S760_PARTIALS_CAP) {
        s760.partial_range_err = 1u;
        return NULL;
    }
    s760.partial_range_err = 0u;
    return &s760.partials[s760.selected_partial];
}

/* Release every note emitted by this app using the note/channel captured at
 * Note On. Call before changing octave or selected Part. This is MIDI note
 * release, not yet a DSP voice allocator panic; add engine panic when voices exist. */
static void s760_release_held_keys(void)
{
    uint32_t k;
    uint32_t active = s760_key_state_force_release(&key_state);
    for (k = 0; k < S760_KEYS; ++k) {
        if ((active >> k) & 1u)
            midi_send((uint8_t)(0x80u | key_channel[k]), key_note[k], 0u);
    }
}

/* Wired to Dinghy's BACKUP_STOP() by the integration wrapper. Release
 * external MIDI notes and ask an initialized local PCM engine to release all
 * voices. Flash remains blocked until its release tails have rendered out. */
static void s760_backup_stop(void)
{
    s760_release_held_keys();
    (void)s760_pcm_queue_all_notes_off(&s760_pcm_queue);
}

/* Flash erase blocks interrupts. Playback-enabled builds fail closed until
 * the audio ISR initializes the engine. active_voices includes release tails. */
#ifndef S760_PCM_PLAYBACK_ENABLED
#define S760_PCM_PLAYBACK_ENABLED 1 /* fail closed unless a silent build opts out explicitly */
#endif
static int s760_voices_silent(void)
{
#if S760_PCM_PLAYBACK_ENABLED
    if (!s760_pcm_engine_ready) return 0;
    return s760_pcm_active_voices(&s760_pcm_engine) == 0u;
#else
    return 1;
#endif
}

/* Settings flash writes require a stable, quiescent audio snapshot. Mask the
 * audio IRQ only while checking queue + voices; never hold it across the
 * potentially long Dinghy settings_save() erase/write operation. The main
 * loop is the sole queue producer, so no new local Note On can be queued
 * between this check and settings_save(). */
static int s760_settings_save_allowed(void)
{
    uint32_t irq_state = irq_save();
    int allowed = s760_pcm_queue_is_empty(&s760_pcm_queue) &&
                  s760_voices_silent();
    irq_restore(irq_state);
    return allowed;
}

#if defined(S760_DINGHY_PLATFORM_SOURCE)
#include "s760_dinghy_slot_loader.inc"
#endif

static void s760_draw_line(uint32_t y, const char *text, uint16_t color)
{
    draw_text_box(6, (int32_t)y, 228, &FONT_S, text, color, 0);
}

static void s760_draw(void)
{
    char line[48];
    s760_part_t *p = &s760.parts[s760.selected_part];

    /* LCD DMA may call the integration wrapper's idle hook while drawing.
     * Clear dirty before drawing so MIDI received during DMA remains dirty. */
    screen_dirty = 0u;
    s760_lcd_idle_active = 1u;
    lcd_fill(0, 0, 240, 240, S760_BG);
    lcd_fill(0, 0, 240, 28, S760_PANEL);
    draw_text_box(6, 3, 170, &FONT_S, mode_name[s760.mode], S760_BRIGHT, 0);
    draw_text_box(176, 3, 58, &FONT_S,
                   s760.save_failed ? "SAVE ERR" : (s760.save_requested ? "WAIT" : ((s760.dirty || s760.settings_dirty) ? "*" : "OK")),
                   s760.save_failed ? S760_RED : (s760.save_requested || s760.dirty || s760.settings_dirty ? S760_AMBER : S760_DIM), 2);

    /* Compact hierarchy breadcrumb: current object context, never a fake
     * claim that the full S-760 storage parser is already implemented. */
    s760_draw_line(32, "VOL 01 > PERF 01", S760_DIM);
    lcd_fill(6, 52, 228, 1, S760_GRID);

    if (s760.mode == S760_PERFORMANCE) {
        s760_draw_line(60, "PERFORMANCE PLAY", S760_GREEN);
        { size_t n = s760_text_begin(line, sizeof line, "PART ");
          n = s760_text_uint(line, sizeof line, n, (uint32_t)s760.selected_part + 1u, 2u);
          n = s760_text_begin(line + n, sizeof line - n, " / CH ") + n;
          (void)s760_text_uint(line, sizeof line, n, (uint32_t)p->midi_channel + 1u, 2u); }
        s760_draw_line(84, line, S760_BRIGHT);
        { size_t n = s760_text_begin(line, sizeof line, "PATCH ");
          (void)s760_text_uint(line, sizeof line, n, (uint32_t)p->patch_id + 1u, 3u); }
        s760_draw_line(108, line, S760_GREEN);
        { size_t n = s760_text_begin(line, sizeof line, "LEV ");
          n = s760_text_uint(line, sizeof line, n, p->level, 3u);
          n = s760_text_begin(line + n, sizeof line - n, "  PAN ") + n;
          (void)s760_text_sint(line, sizeof line, n, p->pan, 2u); }
        s760_draw_line(132, line, S760_GREEN);
        { size_t n = s760_text_begin(line, sizeof line, "OUT ");
          n = s760_text_char(line, sizeof line, n, p->output ? 'B' : 'A');
          n = s760_text_begin(line + n, sizeof line - n, "   OCT ") + n;
          (void)s760_text_sint(line, sizeof line, n, s760.octave, 0u); }
        s760_draw_line(156, line, S760_DIM);
        if (midi_rx_seen) {
            { size_t n = s760_text_begin(line, sizeof line, "RX CH");
              n = s760_text_uint(line, sizeof line, n, (uint32_t)last_rx_channel + 1u, 2u);
              n = s760_text_begin(line + n, sizeof line - n, " NOTE") + n;
              (void)s760_text_uint(line, sizeof line, n, last_rx_note, 3u); }
            s760_draw_line(180, line, S760_DIM);
        } else {
            s760_draw_line(180, "MIDI IN: --", S760_DIM);
        }
    } else if (s760.mode == S760_PATCH) {
        s760_draw_line(60, "PATCH EDIT / KEY ZONE", S760_GREEN);
        { size_t n = s760_text_begin(line, sizeof line, "PATCH ");
          (void)s760_text_uint(line, sizeof line, n, (uint32_t)s760.selected_patch + 1u, 3u); }
        s760_draw_line(84, line, S760_BRIGHT);
        s760_draw_line(108, "KEY RANGE  000 - 127", S760_GREEN);
        s760_draw_line(132, "VEL RANGE  001 - 127", S760_GREEN);
        s760_draw_line(156, "PARTIAL ASSIGNMENT", S760_DIM);
        s760_draw_line(180, "ZONE EDIT: NOT YET WIRED", S760_AMBER);
    } else if (s760.mode == S760_PARTIAL) {
        const s760_partial_t *q = s760_active_partial_ro();
        s760_draw_line(60, "PARTIAL / SMT", S760_GREEN);
        { size_t n = s760_text_begin(line, sizeof line, "PARTIAL ");
          n = s760_text_uint(line, sizeof line, n, (uint32_t)s760.selected_partial + 1u, 3u);
          n = s760_text_begin(line + n, sizeof line - n, " FIELD ") + n;
          (void)s760_text_uint(line, sizeof line, n, s760.selected_field, 0u); }
        s760_draw_line(84, line, S760_BRIGHT);
        if (!q) {
            s760_draw_line(108, "PARTIAL INDEX INVALID", S760_AMBER);
            s760_draw_line(132, "EDIT BLOCKED", S760_RED);
        } else if (q->sample_count > 4u) {
            { size_t n = s760_text_begin(line, sizeof line, "SLOT COUNT ERR: ");
              (void)s760_text_uint(line, sizeof line, n, q->sample_count, 0u); }
            s760_draw_line(108, line, S760_AMBER);
        } else {
            { size_t n = s760_text_begin(line, sizeof line, "SAMPLE SLOTS ");
              n = s760_text_uint(line, sizeof line, n, q->sample_count, 0u);
              (void)s760_text_begin(line + n, sizeof line - n, " / 4"); }
            s760_draw_line(108, line, S760_GREEN);
            { size_t n = s760_text_begin(line, sizeof line, "TVF ");
              n = s760_text_uint(line, sizeof line, n, q->tvf_cutoff, 3u);
              n = s760_text_begin(line + n, sizeof line - n, " RES ") + n;
              (void)s760_text_uint(line, sizeof line, n, q->tvf_resonance, 3u); }
            s760_draw_line(132, line, S760_GREEN);
            { size_t n = s760_text_begin(line, sizeof line, "TVA ");
              n = s760_text_uint(line, sizeof line, n, q->tva_level, 3u);
              n = s760_text_begin(line + n, sizeof line - n, " LFO ") + n;
              (void)s760_text_uint(line, sizeof line, n, q->lfo_rate, 3u); }
            s760_draw_line(156, line, S760_GREEN);
        }
        if (s760.partial_range_err)
            s760_draw_line(180, "OBJECT RANGE ERROR", S760_AMBER);
        else if (s760.save_requested)
            s760_draw_line(180, "SAVE WAIT: AUDIO BUSY", S760_AMBER);
        else if (s760.save_failed)
            s760_draw_line(180, "SAVE FAILED - RETRY", S760_RED);
        else
            s760_draw_line(180, "DSP BACKEND: PENDING", S760_AMBER);
    } else if (s760.mode == S760_SAMPLE) {
        s760_draw_line(60, "SAMPLE EDIT", S760_GREEN);
        { size_t n = s760_text_begin(line, sizeof line, "SAMPLE ");
          (void)s760_text_uint(line, sizeof line, n, (uint32_t)s760.selected_sample + 1u, 3u); }
        s760_draw_line(84, line, S760_BRIGHT);
        s760_draw_line(108, "START / END: PENDING", S760_DIM);
        s760_draw_line(132, "LOOP / ROOT / TUNE", S760_GREEN);
        s760_draw_line(156, "WAVEFORM: PENDING", S760_AMBER);
    } else if (s760.mode == S760_DISK) {
        s760_draw_line(60, "VOLUME / DISK", S760_GREEN);
        s760_draw_line(84, "VOL 01  INTERNAL", S760_BRIGHT);
        s760_draw_line(108, "LOAD / SAVE / IMPORT", S760_DIM);
        s760_draw_line(132, "SAMPLE STORAGE BACKEND", S760_DIM);
        s760_draw_line(156, "NOT YET IMPLEMENTED", S760_AMBER);
    } else {
        s760_draw_line(60, "SYSTEM", S760_GREEN);
        s760_draw_line(84, "USB MIDI: PLATFORM", S760_BRIGHT);
        s760_draw_line(108, "BLE MIDI: BASE DEPENDENT", S760_DIM);
        s760_draw_line(132, "AUDIO ENGINE: PENDING", S760_DIM);
        s760_draw_line(156, "FM-1 240 x 240 RGB565", S760_GREEN);
    }

    lcd_fill(0, 204, 240, 36, S760_PANEL);
    s760_draw_line(208, "SEL:NEXT  EDIT:MODE", S760_WHITE);
    s760_draw_line(224, "HOME:PLAY  SAVE:STORE", S760_DIM);
    s760_lcd_idle_active = 0u;
}

static int s760_lcd_idle_allowed(void)
{
    return s760_lcd_idle_active != 0u;
}

/* Dinghy calls this from the ALNK0 audio interrupt in 256-frame blocks.
 * Initialize lazily because IRQs are enabled before app_main(). The ISR alone
 * mutates engine voices; queue draining is capped at 16 commands per block. */
static void app_audio(int32_t *out, uint32_t frames)
{
    if (!s760_pcm_engine_ready) {
        s760_pcm_init(&s760_pcm_engine, FS, S760_PCM_DEFAULT_RELEASE_MS);
        s760_pcm_engine_ready = 1u;
    }
    (void)s760_pcm_queue_drain(&s760_pcm_queue, &s760_pcm_engine,
                               S760_PCM_QUEUE_MAX_DRAIN);
    (void)s760_pcm_render(&s760_pcm_engine, out, frames);
}

static void s760_send_key(uint32_t key, uint8_t on)
{
    int32_t n = (int32_t)S760_KEY_FIRST + (int32_t)key + (int32_t)s760.octave * 12;
    if (n < 0) n = 0;
    if (n > 127) n = 127;
    if (on) {
        key_note[key] = (uint8_t)n;
        key_channel[key] = s760.parts[s760.selected_part].midi_channel;
        midi_send((uint8_t)(0x90u | key_channel[key]), (uint8_t)n, 100u);
        if (s760_sample_bank_active_sample(&s760_sample_banks) != NULL)
            (void)s760_pcm_queue_note_on(&s760_pcm_queue,
                                         s760_sample_bank_active_sample(&s760_sample_banks),
                                         key_channel[key], key_note[key], 100u,
                                         s760.parts[s760.selected_part].pan);
    } else {
        midi_send((uint8_t)(0x80u | key_channel[key]), key_note[key], 0u);
        (void)s760_pcm_queue_note_off(&s760_pcm_queue, key_channel[key], key_note[key]);
    }
}

static void s760_poll_keys(void)
{
    uint32_t held = fm1_in.notes;
    uint32_t k;
    s760_key_events_t events = s760_key_state_update(
        &key_state, held, fm1_input_note_edges());

    for (k = 0; k < S760_KEYS; ++k) {
        /* Retire an earlier activation before retriggering the same key. */
        if (((events.retriggered | (events.released & ~events.short_tap)) >> k) & 1u)
            s760_send_key(k, 0u);
        if ((events.pressed >> k) & 1u) s760_send_key(k, 1u);
        /* A quick tap can be pressed and released between loop passes. */
        if ((events.short_tap >> k) & 1u) s760_send_key(k, 0u);
        fm1_led_key(KEY_LED(k), (held >> k) & 1u);
    }
}

static void s760_adjust(uint32_t knob, int32_t delta)
{
    s760_part_t *p = &s760.parts[s760.selected_part];
    if (!delta) return;
    if (s760.mode == S760_PERFORMANCE) {
        if (knob == 0u) {
            int32_t v = (int32_t)p->level + delta;
            p->level = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v);
        } else if (knob == 1u) {
            int32_t v = (int32_t)p->pan + delta;
            p->pan = (int8_t)(v < -64 ? -64 : v > 63 ? 63 : v);
        } else if (knob == 2u) {
            int32_t v = (int32_t)p->midi_channel + delta;
            p->midi_channel = (uint8_t)(v < 0 ? 0 : v > 15 ? 15 : v);
        } else if (knob == 3u) {
            int32_t v = (int32_t)p->patch_id + delta;
            p->patch_id = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v);
        }
    } else if (s760.mode == S760_PARTIAL) {
        s760_partial_t *q = s760_active_partial_rw();
        uint8_t *v;
        int32_t n;
        if (!q) { screen_dirty = 1u; return; }
        v = knob == 0u ? &q->tvf_cutoff :
            knob == 1u ? &q->tvf_resonance :
            knob == 2u ? &q->tva_level : &q->lfo_rate;
        n = (int32_t)*v + delta;
        *v = (uint8_t)(n < 0 ? 0 : n > 127 ? 127 : n);
    }
    s760_mark_dirty();
}

/* Shared by the normal main loop and the guarded LCD_IDLE callback.
 * It never draws, calls platform_poll(), or echoes received MIDI. */
static void s760_midi_drain(void)
{
    uint8_t st, d1, d2;
    while (midi_get(&st, &d1, &d2)) {
        if ((st & 0xF0u) == 0x90u && d2) {
            last_rx_note = d1;
            last_rx_channel = st & 0x0Fu;
            midi_rx_seen = 1u;
            screen_dirty = 1u;
        } else if ((st & 0xF0u) == 0x80u ||
                   ((st & 0xF0u) == 0x90u && d2 == 0u)) {
            /* Note-off is consumed; no thru echo, to prevent MIDI loops. */
        }
    }
}

static void app_main(void)
{
    s760_settings_t saved;
    uint32_t released = 0, buttons, i;
    int32_t step;

    s760_defaults();
    s760_sample_bank_init(&s760_sample_banks);
    s760_load_request_init(&s760_load_request);
    s760_zero(&saved, sizeof saved);
    if (settings_load(&saved, sizeof saved) == 0 &&
        saved.magic == S760_SETTINGS_MAGIC && saved.version == S760_SETTINGS_VERSION &&
        saved.octave <= 4u && saved.selected_part < S760_PARTS) {
        s760.octave = (int8_t)((int32_t)saved.octave - 2);
        s760.selected_part = saved.selected_part;
    }
    (void)released;
    s760_draw();

    for (;;) {
        /* Optional offline sample-bank restore hook; when active it owns the
         * main loop until DONE/reboot and prevents UI/MIDI work during erase. */
        if (S760_BACKUP_POLL()) continue;
        platform_poll();
        /* Execute queued slot-load requests in main-loop context only. No UI
         * control submits requests until its mapping contract is approved. */
#if defined(S760_DINGHY_PLATFORM_SOURCE)
        s760_service_sample_load_request();
#endif
        s760_poll_keys();

        buttons = fm1_input_edges(&released);
        if (buttons & (1u << BTN_HOME)) {
            s760.mode = S760_PERFORMANCE;
            screen_dirty = 1;
        }
        if (buttons & (1u << BTN_EDIT)) {
            s760.mode = (uint8_t)((s760.mode + 1u) % S760_MODE_COUNT);
            screen_dirty = 1;
        }
        if (buttons & (1u << BTN_SEL)) {
            s760_release_held_keys();
            s760.selected_part = (uint8_t)((s760.selected_part + 1u) % S760_PARTS);
            s760.selected_patch = s760.parts[s760.selected_part].patch_id;
            s760.settings_dirty = 1u;
            screen_dirty = 1u;
        }
        if (buttons & (1u << BTN_ENV)) {
            s760.mode = S760_PARTIAL;
            s760.selected_field = 0;
            screen_dirty = 1;
        }
        if (buttons & (1u << BTN_LFO)) {
            s760.mode = S760_PARTIAL;
            s760.selected_field = 3;
            screen_dirty = 1;
        }
        if (buttons & (1u << BTN_GLO)) {
            s760.mode = S760_SYSTEM;
            screen_dirty = 1;
        }
        if (buttons & (1u << BTN_SAVE)) {
            s760.save_requested = 1u;
            s760.save_failed = 0u;
            screen_dirty = 1u;
        }
        if (buttons & (1u << BTN_OCT_DOWN)) {
            if (s760.octave > -2) { s760_release_held_keys(); --s760.octave; s760.settings_dirty = 1u; screen_dirty = 1u; }
        }
        if (buttons & (1u << BTN_OCT_UP)) {
            if (s760.octave < 2) { s760_release_held_keys(); ++s760.octave; s760.settings_dirty = 1u; screen_dirty = 1u; }
        }

        step = fm1_enc_take(ENC_SELECT);
        if (step) {
            int32_t v = (int32_t)s760.selected_part + step;
            while (v < 0) v += (int32_t)S760_PARTS;
            s760_release_held_keys();
            s760.selected_part = (uint8_t)(v % (int32_t)S760_PARTS);
            s760.selected_patch = s760.parts[s760.selected_part].patch_id;
            s760.settings_dirty = 1u;
            screen_dirty = 1u;
        }
        step = fm1_enc_take(ENC_PRESETS);
        if (step) {
            int32_t v = (int32_t)s760.selected_patch + step;
            while (v < 0) v += (int32_t)S760_PATCHES;
            s760.selected_patch = (uint8_t)(v % (int32_t)S760_PATCHES);
            s760.parts[s760.selected_part].patch_id = s760.selected_patch;
            s760_mark_dirty();
        }
        step = fm1_enc_take(ENC_ALGORITHM);
        if (step) {
            int32_t v = (int32_t)s760.selected_partial + step;
            while (v < 0) v += (int32_t)S760_PARTIALS_CAP;
            s760.selected_partial = (uint8_t)(v % (int32_t)S760_PARTIALS_CAP);
            s760.partial_range_err = 0u;
            screen_dirty = 1u;
        }
        for (i = 0; i < 4u; ++i) {
            uint32_t enc = (uint32_t)(ENC_KNOB1 + i);
            step = fm1_enc_take(enc);
            if (step) s760_adjust(i, step);
        }

        s760_midi_drain();

        if (s760.save_requested && s760_settings_save_allowed()) {
            saved.magic = S760_SETTINGS_MAGIC;
            saved.version = S760_SETTINGS_VERSION;
            saved.octave = (uint8_t)((int32_t)s760.octave + 2);
            saved.selected_part = s760.selected_part;
            /* master_level is deliberately not persisted: the pinned Dinghy
             * platform reads the physical MASTER ADC and applies output gain. */
            /* Dinghy settings_save() supplies length + CRC32. Sector erase
             * masks interrupts for ~50 ms; call only when the sampler is silent. */
            if (settings_save(&saved, (uint32_t)sizeof saved) == 0) {
                s760.settings_dirty = 0u;
                s760.save_requested = 0u;
                s760.save_failed = 0u;
            } else {
                s760.save_requested = 0u;
                s760.save_failed = 1u;
            }
            screen_dirty = 1u;
        }
        if (screen_dirty) s760_draw();
        /* Flash operations are never called from app_audio(). */
    }
}
