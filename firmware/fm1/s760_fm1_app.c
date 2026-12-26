/*
 * Roland S-760 / FM-1 — first firmware UI and MIDI-control slice.
 *
 * Integration target: the Dinghy/Felucca-family FM-1 application contract
 * documented in the FM-1 community API reference. This file is an app layer,
 * not a complete firmware image and not a sample playback engine.
 *
 * The 27-note keyboard always emits musical MIDI notes. No key is borrowed
 * for navigation. Audio rendering is intentionally left to the forthcoming
 * sample engine; app_audio() is silent in this UI bring-up slice.
 *
 * Platform API used here: fm1_in, fm1_input_edges,
 * fm1_enc_take, fm1_led_key, KEY_LED, lcd_fill, draw_text_box, FONT_S,
 * FONT_L, RGB, C_BLACK, C_WHITE, midi_get, midi_send, platform_poll,
 * settings_load, settings_save, fm1_ms.
 */
#include <stdint.h>
#include "s760_format.h"
#include <stddef.h>
#include "../common/s760_key_state.h"
#include "../common/s760_audio_runtime.h"

#ifdef S760_AUDIO_PROFILE
extern void fm1_audio_profile_snapshot(uint32_t *blocks, uint32_t *last_ticks,
                                       uint32_t *max_ticks, uint32_t *over_80,
                                       uint32_t *deadline_misses);
#endif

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
static uint8_t key_note[S760_KEYS];
static uint8_t key_channel[S760_KEYS];
static s760_key_state_t key_state;
static uint8_t last_rx_note = 0;
static uint8_t last_rx_channel = 0;
static uint8_t midi_rx_seen = 0;
static uint8_t screen_dirty = 1;
static uint8_t s760_drawing = 0u;

/* Pinned Dinghy defines FS=44100u before this app is included. */
#define S760_AUDIO_OUTPUT_RATE_HZ 44100u
#if defined(FS) && FS != S760_AUDIO_OUTPUT_RATE_HZ
#error "S-760 runtime bootstrap rate must match the pinned Dinghy audio rate"
#endif
static s760_audio_runtime_t s760_audio_runtime;
static const s760_pcm_sample_t *const s760_boot_slots[S760_AUDIO_RUNTIME_SLOTS] = {
    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL
};
static volatile uint8_t s760_runtime_boot_status;

static const char *const mode_name[S760_MODE_COUNT] = {
    "PERFORMANCE", "PATCH", "PARTIAL", "SAMPLE", "DISK", "SYSTEM"
};

static void s760_zero(void *destination, size_t count)
{
    unsigned char *bytes = (unsigned char *)destination;
    while (count--)
        *bytes++ = 0u;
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

/* Wired to Dinghy's BACKUP_STOP() by the integration wrapper. The current
 * app_audio() is deliberately silent; stop/mute the real voice engine here
 * before PCM playback is enabled. */
static void s760_backup_stop(void)
{
    s760_release_held_keys();
}

/* Valid only while app_audio() is silent. Replace with voice + release-tail
 * accounting before PCM playback is enabled. Dinghy flash erase blocks IRQs. */
static int s760_voices_silent(void)
{
    return 1;
}

/* Shared MIDI queue drain for the main loop and Dinghy's LCD_IDLE callback.
 * The callback is active only while this app owns a screen redraw. */
static void s760_drain_midi(void)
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

static void s760_lcd_idle(void)
{
    if (s760_drawing) s760_drain_midi();
}

static void s760_draw_line(uint32_t y, const char *text, uint16_t color)
{
    draw_text_box(6, (int32_t)y, 228, &FONT_S, text, color, 0);
}

static void s760_draw(void)
{
    char line[48];
    screen_dirty = 0u;
    s760_drawing = 1u;
    s760_part_t *p = &s760.parts[s760.selected_part];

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

#ifdef S760_AUDIO_PROFILE
    {
        uint32_t blocks, last_ticks, max_ticks, over_80, deadline_misses;
        fm1_audio_profile_snapshot(&blocks, &last_ticks, &max_ticks,
                                   &over_80, &deadline_misses);
        s760_draw_line(60, "ALNK0 FULL PATH / PCM MUTED", S760_GREEN);
        (void)s760_format(line, sizeof line, "BLOCKS %u", (unsigned)blocks);
        s760_draw_line(84, line, S760_BRIGHT);
        (void)s760_format(line, sizeof line, "LAST %u TICKS", (unsigned)last_ticks);
        s760_draw_line(108, line, S760_GREEN);
        (void)s760_format(line, sizeof line, "MAX %u TICKS", (unsigned)max_ticks);
        s760_draw_line(132, line, S760_BRIGHT);
        (void)s760_format(line, sizeof line, "OVER 80 PCT %u", (unsigned)over_80);
        s760_draw_line(156, line, S760_AMBER);
        (void)s760_format(line, sizeof line, "DEADLINE MISS %u", (unsigned)deadline_misses);
        s760_draw_line(180, line, deadline_misses ? S760_RED : S760_GREEN);
        lcd_fill(0, 204, 240, 36, S760_PANEL);
        s760_draw_line(208, "PROFILE BUILD - NO PLAYBACK", S760_WHITE);
        s760_draw_line(224, "TIMER4 24 MHz / 44.1 kHz", S760_DIM);
        s760_drawing = 0u;
        return;
    }
#endif

    if (s760.mode == S760_PERFORMANCE) {
        s760_draw_line(60, "PERFORMANCE PLAY", S760_GREEN);
        (void)s760_format(line, sizeof line, "PART %02u / CH %02u",
                       (unsigned)(s760.selected_part + 1u),
                       (unsigned)(p->midi_channel + 1u));
        s760_draw_line(84, line, S760_BRIGHT);
        (void)s760_format(line, sizeof line, "PATCH %03u", (unsigned)(p->patch_id + 1u));
        s760_draw_line(108, line, S760_GREEN);
        (void)s760_format(line, sizeof line, "LEV %03u  PAN %+03d",
                       (unsigned)p->level, (int)p->pan);
        s760_draw_line(132, line, S760_GREEN);
        (void)s760_format(line, sizeof line, "OUT %c   OCT %+d",
                       p->output ? 'B' : 'A', (int)s760.octave);
        s760_draw_line(156, line, S760_DIM);
        if (midi_rx_seen) {
            (void)s760_format(line, sizeof line, "RX CH%02u NOTE%03u",
                           (unsigned)(last_rx_channel + 1u), (unsigned)last_rx_note);
            s760_draw_line(180, line, S760_DIM);
        } else {
            s760_draw_line(180, "MIDI IN: --", S760_DIM);
        }
    } else if (s760.mode == S760_PATCH) {
        s760_draw_line(60, "PATCH EDIT / KEY ZONE", S760_GREEN);
        (void)s760_format(line, sizeof line, "PATCH %03u", (unsigned)(s760.selected_patch + 1u));
        s760_draw_line(84, line, S760_BRIGHT);
        s760_draw_line(108, "KEY RANGE  000 - 127", S760_GREEN);
        s760_draw_line(132, "VEL RANGE  001 - 127", S760_GREEN);
        s760_draw_line(156, "PARTIAL ASSIGNMENT", S760_DIM);
        s760_draw_line(180, "ZONE EDIT: NOT YET WIRED", S760_AMBER);
    } else if (s760.mode == S760_PARTIAL) {
        const s760_partial_t *q = s760_active_partial_ro();
        s760_draw_line(60, "PARTIAL / SMT", S760_GREEN);
        (void)s760_format(line, sizeof line, "PARTIAL %03u FIELD %u",
                       (unsigned)(s760.selected_partial + 1u), (unsigned)s760.selected_field);
        s760_draw_line(84, line, S760_BRIGHT);
        if (!q) {
            s760_draw_line(108, "PARTIAL INDEX INVALID", S760_AMBER);
            s760_draw_line(132, "EDIT BLOCKED", S760_RED);
        } else if (q->sample_count > 4u) {
            (void)s760_format(line, sizeof line, "SLOT COUNT ERR: %u", (unsigned)q->sample_count);
            s760_draw_line(108, line, S760_AMBER);
        } else {
            (void)s760_format(line, sizeof line, "SAMPLE SLOTS %u / 4", (unsigned)q->sample_count);
            s760_draw_line(108, line, S760_GREEN);
            (void)s760_format(line, sizeof line, "TVF %03u RES %03u", (unsigned)q->tvf_cutoff, (unsigned)q->tvf_resonance);
            s760_draw_line(132, line, S760_GREEN);
            (void)s760_format(line, sizeof line, "TVA %03u LFO %03u", (unsigned)q->tva_level, (unsigned)q->lfo_rate);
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
        (void)s760_format(line, sizeof line, "SAMPLE %03u", (unsigned)(s760.selected_sample + 1u));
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
    s760_drawing = 0u;
}

/* This first slice intentionally produces no audio. The sampler renderer
 * will replace this function only after the PCM/sample storage path is tested.
 * The platform's output buffer is zeroed before this callback. */
/* Called by the fork-specific platform hook before global IRQ enable.
 * It initializes only the empty runtime; no sample memory or flash is touched. */
__attribute__((used, noinline))
static void s760_pre_irq_init(void)
{
    s760_runtime_boot_status =
        (uint8_t)(s760_audio_runtime_init(&s760_audio_runtime, S760_AUDIO_OUTPUT_RATE_HZ,
                                          S760_PCM_DEFAULT_RELEASE_MS,
                                          s760_boot_slots) == 0 ? 1u : 0xFFu);
}

static void app_audio(int32_t *out, uint32_t frames)
{
    (void)out;
    (void)frames;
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
    } else {
        midi_send((uint8_t)(0x80u | key_channel[key]), key_note[key], 0u);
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

static void app_main(void)
{
    s760_settings_t saved;
    uint32_t released = 0, buttons, i;
    int32_t step;
#ifdef S760_AUDIO_PROFILE
    uint32_t profile_refresh_ticks;
#endif

    s760_defaults();
#ifdef S760_AUDIO_PROFILE
    profile_refresh_ticks = fm1_ticks();
#endif
    memset(&saved, 0, sizeof saved);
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

        s760_drain_midi();

        if (s760.save_requested && s760_voices_silent()) {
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
#ifdef S760_AUDIO_PROFILE
        if ((uint32_t)(fm1_ticks() - profile_refresh_ticks) >= 6000000u) {
            profile_refresh_ticks = fm1_ticks();
            screen_dirty = 1u;
        }
#endif
        if (screen_dirty) s760_draw();
        /* Flash operations are never called from app_audio(). */
    }
}
