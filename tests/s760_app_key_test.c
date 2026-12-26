#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint32_t notes; } fm1_input_t;
static fm1_input_t fm1_in;
static uint32_t next_note_edges;
static uint32_t midi_count;
static uint32_t midi_rx_count;
static uint32_t irq_mask_depth;
static uint32_t irq_save_count;
static uint32_t irq_restore_count;
static uint32_t irq_save(void)
{
    uint32_t previous = irq_mask_depth;
    ++irq_mask_depth;
    ++irq_save_count;
    return previous;
}
static void irq_restore(uint32_t state)
{
    irq_mask_depth = state;
    ++irq_restore_count;
}
static struct { uint8_t status, d1, d2; } midi_rx_events[8];
static int s760_lcd_idle_allowed(void);
static void s760_midi_drain(void);
static struct { uint8_t status, d1, d2; } midi_events[64];

#define RGB(r,g,b) ((uint16_t)((((uint16_t)(r) & 31u) << 11) | (((uint16_t)(g) & 63u) << 5) | ((uint16_t)(b) & 31u)))
#define C_BLACK 0u
#define C_WHITE 0xFFFFu
static const int FONT_S = 1;
#define BTN_OCT_DOWN 0u
#define BTN_OCT_UP 1u
#define BTN_ENV 4u
#define BTN_LFO 5u
#define BTN_EDIT 6u
#define BTN_GLO 7u
#define BTN_HOME 8u
#define BTN_SAVE 9u
#define BTN_SEL 3u
#define ENC_SELECT 0u
#define ENC_ALGORITHM 1u
#define ENC_KNOB1 2u
#define ENC_PRESETS 6u
#define KEY_LED(k) (14u + (k))
#define FS 44100u

static void lcd_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{ (void)x; (void)y; (void)w; (void)h; (void)c; }
static void draw_text_box(int32_t x, int32_t y, int32_t w, const int *font,
                          const char *s, uint16_t c, int align)
{
    (void)x; (void)y; (void)w; (void)font; (void)s; (void)c; (void)align;
    if (s760_lcd_idle_allowed()) s760_midi_drain();
}
static void fm1_led_key(uint32_t id, int on) { (void)id; (void)on; }
static uint32_t fm1_input_edges(uint32_t *released)
{ if (released) *released = 0u; return 0u; }
static uint32_t fm1_input_note_edges(void)
{ uint32_t r = next_note_edges; next_note_edges = 0u; return r; }
static int32_t fm1_enc_take(uint32_t encoder) { (void)encoder; return 0; }
static int midi_get(uint8_t *status, uint8_t *d1, uint8_t *d2)
{
    if (midi_rx_count == 0u) return 0;
    *status = midi_rx_events[0].status;
    *d1 = midi_rx_events[0].d1;
    *d2 = midi_rx_events[0].d2;
    --midi_rx_count;
    if (midi_rx_count) memmove(&midi_rx_events[0], &midi_rx_events[1],
                               midi_rx_count * sizeof midi_rx_events[0]);
    return 1;
}
static void midi_send(uint8_t status, uint8_t d1, uint8_t d2)
{
    assert(midi_count < sizeof midi_events / sizeof midi_events[0]);
    midi_events[midi_count].status = status;
    midi_events[midi_count].d1 = d1;
    midi_events[midi_count].d2 = d2;
    ++midi_count;
}
static void platform_poll(void) {}
static int settings_load(void *p, uint32_t n) { (void)p; (void)n; return -1; }
static int settings_save(const void *p, uint32_t n) { (void)p; (void)n; return 0; }

#include "../firmware/fm1/s760_fm1_app.c"

static void reset_fixture(void)
{
    memset(&fm1_in, 0, sizeof fm1_in);
    memset(&key_state, 0, sizeof key_state);
    memset(&s760_pcm_engine, 0, sizeof s760_pcm_engine);
    s760_pcm_queue_init(&s760_pcm_queue);
    memset(&s760_sample_banks, 0, sizeof s760_sample_banks);
    s760_sample_banks.active_index = S760_SAMPLE_BANK_INVALID;
    s760_pcm_engine_ready = 0u;
    memset(key_note, 0, sizeof key_note);
    memset(key_channel, 0, sizeof key_channel);
    next_note_edges = 0u;
    midi_count = 0u;
    midi_rx_count = 0u;
    s760_defaults();
    s760.parts[0].midi_channel = 2u;
}

static void test_lcd_idle_midi_drain_is_draw_scoped_and_preserves_dirty(void)
{
    reset_fixture();
    assert(s760_lcd_idle_allowed() == 0);
    midi_rx_events[0].status = 0x92u;
    midi_rx_events[0].d1 = 67u;
    midi_rx_events[0].d2 = 100u;
    midi_rx_count = 1u;
    s760_draw();
    assert(midi_rx_count == 0u);
    assert(midi_rx_seen == 1u);
    assert(last_rx_note == 67u);
    assert(last_rx_channel == 2u);
    /* MIDI arrived while the screen was being drawn; it must schedule another
     * pass instead of being cleared by the end of the current draw. */
    assert(screen_dirty == 1u);
    assert(s760_lcd_idle_allowed() == 0);
}

static void test_normal_press_and_release(void)
{
    reset_fixture();
    fm1_in.notes = 1u;
    next_note_edges = 1u;
    s760_poll_keys();
    assert(midi_count == 1u);
    assert(midi_events[0].status == 0x92u);
    assert(midi_events[0].d1 == 53u && midi_events[0].d2 == 100u);

    fm1_in.notes = 0u;
    s760_poll_keys();
    assert(midi_count == 2u);
    assert(midi_events[1].status == 0x82u);
    assert(midi_events[1].d1 == 53u && midi_events[1].d2 == 0u);
}

static void test_short_tap_is_balanced(void)
{
    reset_fixture();
    fm1_in.notes = 0u;
    next_note_edges = 1u << 1;
    s760_poll_keys();
    assert(midi_count == 2u);
    assert(midi_events[0].status == 0x92u && midi_events[0].d1 == 54u);
    assert(midi_events[1].status == 0x82u && midi_events[1].d1 == 54u);
}

static void test_forced_release_does_not_retrigger_held_key(void)
{
    reset_fixture();
    fm1_in.notes = 1u;
    next_note_edges = 1u;
    s760_poll_keys();
    assert(midi_count == 1u);

    s760.parts[0].midi_channel = 5u;
    s760_release_held_keys();
    assert(midi_count == 2u);
    assert(midi_events[1].status == 0x82u); /* captured old channel */

    s760_poll_keys(); /* key remains physically held */
    assert(midi_count == 2u); /* no accidental Note On on channel 6 */

    fm1_in.notes = 0u;
    s760_poll_keys(); /* physical release clears suppression */
    fm1_in.notes = 1u;
    next_note_edges = 1u;
    s760_poll_keys();
    assert(midi_count == 3u);
    assert(midi_events[2].status == 0x95u); /* new channel */
}

static void test_repress_releases_old_activation_first(void)
{
    reset_fixture();
    fm1_in.notes = 1u;
    next_note_edges = 1u;
    s760_poll_keys();
    assert(midi_count == 1u);

    next_note_edges = 1u; /* release + re-press happened between polls */
    s760_poll_keys();
    assert(midi_count == 3u);
    assert(midi_events[1].status == 0x82u); /* old note off */
    assert(midi_events[2].status == 0x92u); /* then new note on */
}


static void test_active_key_quick_tap_retires_old_before_new_pair(void)
{
    reset_fixture();
    fm1_in.notes = 1u;
    next_note_edges = 1u;
    s760_poll_keys();
    assert(midi_count == 1u);

    fm1_in.notes = 0u; /* release and re-press/release all between polls */
    next_note_edges = 1u;
    s760_poll_keys();
    assert(midi_count == 4u);
    assert(midi_events[1].status == 0x82u); /* retire old activation */
    assert(midi_events[2].status == 0x92u); /* new quick tap Note On */
    assert(midi_events[3].status == 0x82u); /* balance the quick tap */
}



static void test_settings_save_gate_uses_irq_safe_queue_and_voice_snapshot(void)
{
    reset_fixture();
    irq_mask_depth = irq_save_count = irq_restore_count = 0u;
    s760_pcm_init(&s760_pcm_engine, FS, S760_PCM_DEFAULT_RELEASE_MS);
    s760_pcm_engine_ready = 1u;

    assert(s760_settings_save_allowed() != 0);
    assert(irq_mask_depth == 0u);
    assert(irq_save_count == 1u && irq_restore_count == 1u);

    /* A queued Note On must block flash erase even before the ISR has
     * converted it into an active voice. */
    s760_pcm_queue.head = 1u;
    assert(s760_settings_save_allowed() == 0);
    assert(irq_mask_depth == 0u);
    assert(irq_save_count == 2u && irq_restore_count == 2u);

    s760_pcm_queue.head = s760_pcm_queue.tail;
    s760_pcm_engine.voices[0].active = 1u; /* includes release-tail ownership */
#if S760_PCM_PLAYBACK_ENABLED
    assert(s760_settings_save_allowed() == 0);
#else
    /* Silent builds have no PCM voice ownership to protect. */
    assert(s760_settings_save_allowed() != 0);
#endif
    assert(irq_mask_depth == 0u);
    assert(irq_save_count == 3u && irq_restore_count == 3u);
}

static void test_flash_write_gate_fails_closed_with_pcm_enabled(void)
{
    reset_fixture();
    /* Default builds fail closed; an explicitly silent build may opt out. */
#if S760_PCM_PLAYBACK_ENABLED
    assert(s760_voices_silent() == 0);
#else
    assert(s760_voices_silent() != 0);
#endif
}

static void test_voice_silence_tracks_release_tail(void)
{
    static const int16_t pcm[16] = {
        1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000,
        9000, 10000, 11000, 12000, 13000, 14000, 15000, 16000
    };
    const s760_pcm_sample_t sample = {
        pcm, 16u, 1000u, 0u, 0u, 60u, 0, 0u
    };
    int32_t out[8];
    s760_voice_handle_t handle;

    reset_fixture();
#if S760_PCM_PLAYBACK_ENABLED
    assert(s760_voices_silent() == 0); /* unbound engine is fail-closed */
#endif
    s760_pcm_init(&s760_pcm_engine, 1000u, 4u);
    s760_pcm_engine_ready = 1u;
    assert(s760_voices_silent() != 0); /* ready and empty */

    handle = s760_pcm_note_on_owned(&s760_pcm_engine, &sample, 2u, 60u, 127u, 0);
    assert(handle != S760_VOICE_HANDLE_INVALID);
    assert(s760_pcm_active_voices(&s760_pcm_engine) == 1u);
#if S760_PCM_PLAYBACK_ENABLED
    assert(s760_voices_silent() == 0);
#else
    assert(s760_voices_silent() != 0);
#endif

    assert(s760_pcm_note_off_handle(&s760_pcm_engine, handle) == 0);
    assert(s760_pcm_active_voices(&s760_pcm_engine) == 1u);
    assert(s760_pcm_engine.voices[handle & 3u].releasing == 1u);
#if S760_PCM_PLAYBACK_ENABLED
    assert(s760_voices_silent() == 0); /* release tail still owns the voice */
#else
    assert(s760_voices_silent() != 0);
#endif

    assert(s760_pcm_render(&s760_pcm_engine, out, 3u) == 0);
    assert(s760_pcm_active_voices(&s760_pcm_engine) == 1u);
#if S760_PCM_PLAYBACK_ENABLED
    assert(s760_voices_silent() == 0);
#else
    assert(s760_voices_silent() != 0);
#endif
    assert(s760_pcm_render(&s760_pcm_engine, out, 1u) == 0);
    assert(s760_pcm_active_voices(&s760_pcm_engine) == 0u);
    assert(s760_voices_silent() != 0);
}

static void test_backup_stop_starts_pcm_release_tail(void)
{
    static const int16_t pcm[16] = {
        1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000,
        9000, 10000, 11000, 12000, 13000, 14000, 15000, 16000
    };
    const s760_pcm_sample_t sample = {
        pcm, 16u, 1000u, 0u, 0u, 60u, 0, 0u
    };
    int32_t out[8];

    reset_fixture();
    s760_pcm_init(&s760_pcm_engine, 1000u, 4u);
    s760_pcm_engine_ready = 1u;
    assert(s760_pcm_note_on(&s760_pcm_engine, &sample, 60u, 127u, 0) == 0);
    s760_backup_stop();
    assert(s760_pcm_active_voices(&s760_pcm_engine) == 1u);
    assert(s760_pcm_engine.voices[0].releasing == 0u); /* producer never mutates engine */
    app_audio(out, 1u); /* ISR consumes All Notes Off */
    assert(s760_pcm_engine.voices[0].releasing == 1u);
#if S760_PCM_PLAYBACK_ENABLED
    assert(s760_voices_silent() == 0);
#else
    assert(s760_voices_silent() != 0);
#endif
    app_audio(out, 3u);
    assert(s760_pcm_active_voices(&s760_pcm_engine) == 0u);
    assert(s760_voices_silent() != 0);
}

static void test_backup_stop_releases_all_active_notes(void)
{
    reset_fixture();
    fm1_in.notes = 3u;
    next_note_edges = 3u;
    s760_poll_keys();
    assert(midi_count == 2u);

    s760_backup_stop();
    assert(midi_count == 4u);
    assert(midi_events[2].status == 0x82u);
    assert(midi_events[3].status == 0x82u);

    s760_poll_keys(); /* still held: backup stop must suppress retrigger */
    assert(midi_count == 4u);
}


static void test_audio_callback_initializes_and_renders_pcm_workspace(void)
{
    int32_t out[512];
    uint32_t i;
    reset_fixture();
    for (i = 0u; i < 512u; ++i) out[i] = 12345;
    assert(s760_pcm_engine_ready == 0u);
    app_audio(out, 256u);
    assert(s760_pcm_engine_ready == 1u);
    assert(s760_pcm_engine.output_rate_hz == FS);
    assert(s760_pcm_engine.release_ms == S760_PCM_DEFAULT_RELEASE_MS);
    assert(s760_pcm_active_voices(&s760_pcm_engine) == 0u);
    for (i = 0u; i < 512u; ++i) assert(out[i] == 0);
    assert(s760_voices_silent() != 0);
}


static void test_app_note_events_are_consumed_only_by_audio_isr(void)
{
    static const int16_t pcm_fixture[2048] = {
        1000, 1000, 1000, 1000, 1000, 1000, 1000, 1000
    };
    static const s760_pcm_sample_t sample_fixture = {
        pcm_fixture, 2048u, 44100u, 0u, 0u, 53u, 0, 0u
    };
    int32_t out[512];
    reset_fixture();
    s760_sample_banks.active_index = 0u;
    s760_sample_banks.banks[0].state = S760_SAMPLE_BANK_ACTIVE;
    s760_sample_banks.banks[0].view.pcm_sample = sample_fixture;
    s760_send_key(0u, 1u);
    assert(s760_pcm_active_voices(&s760_pcm_engine) == 0u);
    assert(s760_pcm_queue.head != s760_pcm_queue.tail);
    app_audio(out, 256u);
    assert(s760_pcm_engine_ready == 1u);
    assert(s760_pcm_active_voices(&s760_pcm_engine) == 1u);
    s760_send_key(0u, 0u);
    assert(s760_pcm_engine.voices[0].releasing == 0u);
    app_audio(out, 256u);
    assert(s760_pcm_engine.voices[0].releasing == 1u);
    assert(s760_pcm_active_voices(&s760_pcm_engine) == 1u);
    s760_backup_stop();
    app_audio(out, 256u);
    assert(s760_pcm_engine.voices[0].releasing == 1u);
}

int main(void)
{
    test_app_note_events_are_consumed_only_by_audio_isr();
    test_lcd_idle_midi_drain_is_draw_scoped_and_preserves_dirty();
    test_audio_callback_initializes_and_renders_pcm_workspace();
    test_normal_press_and_release();
    test_short_tap_is_balanced();
    test_forced_release_does_not_retrigger_held_key();
    test_repress_releases_old_activation_first();
    test_active_key_quick_tap_retires_old_before_new_pair();
    test_backup_stop_releases_all_active_notes();
    test_voice_silence_tracks_release_tail();
    test_backup_stop_starts_pcm_release_tail();
    test_flash_write_gate_fails_closed_with_pcm_enabled();
    test_settings_save_gate_uses_irq_safe_queue_and_voice_snapshot();
    puts("S-760 app key integration tests: PASS");
    return 0;
}
