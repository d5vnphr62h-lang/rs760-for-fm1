#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint32_t notes; } fm1_input_t;
static fm1_input_t fm1_in;
static uint32_t next_note_edges;
static uint32_t midi_count;
static struct { uint8_t status, d1, d2; } midi_in_events[64];
static uint32_t midi_in_read, midi_in_write;
static uint32_t midi_in_drops, midi_usb_held;
static uint32_t midi_interleave_remaining;
#define DINGHY_MIDI_MQ 64u
#define DINGHY_EP1_ROOM 24u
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

static void lcd_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{ (void)x; (void)y; (void)w; (void)h; (void)c; }
static void draw_text_box(int32_t x, int32_t y, int32_t w, const int *font,
                          const char *s, uint16_t c, int align)
{ (void)x; (void)y; (void)w; (void)font; (void)s; (void)c; (void)align; }
static void fm1_led_key(uint32_t id, int on) { (void)id; (void)on; }
static uint32_t fm1_input_edges(uint32_t *released)
{ if (released) *released = 0u; return 0u; }
static uint32_t fm1_input_note_edges(void)
{ uint32_t r = next_note_edges; next_note_edges = 0u; return r; }
static int32_t fm1_enc_take(uint32_t encoder) { (void)encoder; return 0; }
static int midi_get(uint8_t *status, uint8_t *d1, uint8_t *d2)
{
    if (midi_in_read == midi_in_write) return 0;
    *status = midi_in_events[midi_in_read % DINGHY_MIDI_MQ].status;
    *d1 = midi_in_events[midi_in_read % DINGHY_MIDI_MQ].d1;
    *d2 = midi_in_events[midi_in_read % DINGHY_MIDI_MQ].d2;
    ++midi_in_read;
    /* Deterministic serialized producer injection after a consumer pop. */
    if (midi_interleave_remaining) {
        --midi_interleave_remaining;
        assert(midi_in_write - midi_in_read < DINGHY_MIDI_MQ);
        midi_in_events[midi_in_write % DINGHY_MIDI_MQ].status = 0x90u;
        midi_in_events[midi_in_write % DINGHY_MIDI_MQ].d1 = 72u;
        midi_in_events[midi_in_write % DINGHY_MIDI_MQ].d2 = 100u;
        ++midi_in_write;
    }
    return 1;
}
static void midi_queue_push(uint8_t status, uint8_t d1, uint8_t d2)
{
    assert(midi_in_write - midi_in_read < DINGHY_MIDI_MQ);
    midi_in_events[midi_in_write % DINGHY_MIDI_MQ].status = status;
    midi_in_events[midi_in_write % DINGHY_MIDI_MQ].d1 = d1;
    midi_in_events[midi_in_write % DINGHY_MIDI_MQ].d2 = d2;
    ++midi_in_write;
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
    memset(key_note, 0, sizeof key_note);
    memset(key_channel, 0, sizeof key_channel);
    next_note_edges = 0u;
    midi_count = 0u;
    midi_in_read = midi_in_write = 0u;
    midi_in_drops = midi_usb_held = 0u;
    midi_interleave_remaining = 0u;
    s760_drawing = 0u;
    screen_dirty = 0u;
    midi_rx_seen = 0u;
    s760_defaults();
    s760.parts[0].midi_channel = 2u;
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

static void test_lcd_idle_services_midi_only_during_s760_redraw(void)
{
    reset_fixture();
    midi_queue_push(0x93u, 67u, 100u);
    s760_lcd_idle();
    assert(midi_in_read == 0u); /* platform update/crash screens: callback is inert */

    s760_drawing = 1u;
    s760_lcd_idle();
    s760_drawing = 0u;
    assert(midi_in_read == 1u);
    assert(midi_rx_seen == 1u);
    assert(last_rx_channel == 3u && last_rx_note == 67u);
    assert(screen_dirty == 1u); /* redraw event is not cleared by the active draw */
}


static void test_lcd_idle_drains_full_sustained_midi_burst(void)
{
    uint32_t i;
    reset_fixture();
    /* Fill the complete mock receive queue with alternating note traffic. */
    for (i = 0u; i < 64u; ++i)
        midi_queue_push((uint8_t)(0x90u | (i & 0x0Fu)),
                        (uint8_t)(48u + (i % 48u)), 100u);

    s760_drawing = 1u;
    s760_lcd_idle();
    s760_drawing = 0u;

    assert(midi_in_read == 64u);
    assert(midi_in_read == midi_in_write);
    assert(midi_rx_seen == 1u);
    assert(last_rx_channel == 15u);
    assert(last_rx_note == (uint8_t)(48u + (63u % 48u)));
    assert(screen_dirty == 1u);
}


/* Test-only producer model transcribed from pinned Dinghy 0.6.1:
 * usb.c MQ=64, EP1_ROOM=16+8, and midi_uart.c drops TRS messages only
 * when the shared ring is full. This is not a link of the GPL platform code. */
static uint32_t midi_queue_used(void)
{
    return midi_in_write - midi_in_read;
}
static int dinghy_mock_usb_ep1_take(uint32_t packet_events)
{
    if (DINGHY_MIDI_MQ - midi_queue_used() < DINGHY_EP1_ROOM) {
        ++midi_usb_held; /* EP1 remains pending / host is NAKed */
        return 0;
    }
    while (packet_events--) midi_queue_push(0x90u, 60u, 100u);
    return 1;
}
static int dinghy_mock_trs_push(uint8_t status, uint8_t note)
{
    if (midi_queue_used() >= DINGHY_MIDI_MQ) {
        ++midi_in_drops;
        return 0;
    }
    midi_queue_push(status, note, 100u);
    return 1;
}
static void test_dinghy_queue_pressure_usb_backpressure_and_trs_drop(void)
{
    uint32_t i;
    reset_fixture();

    /* At 40 queued events exactly 24 slots remain: one 16-event USB packet
     * is accepted, leaving the eight slots reserved for the TRS producer. */
    for (i = 0u; i < 40u; ++i)
        assert(dinghy_mock_trs_push(0x90u, (uint8_t)(40u + (i % 40u))));
    assert(midi_queue_used() == 40u);
    assert(dinghy_mock_usb_ep1_take(16u) == 1);
    assert(midi_queue_used() == 56u);

    /* A second USB packet is held, not consumed, while fewer than 24 slots
     * remain. The TRS producer can still use the reserved eight slots. */
    assert(dinghy_mock_usb_ep1_take(16u) == 0);
    assert(midi_usb_held == 1u);
    assert(midi_queue_used() == 56u);
    for (i = 0u; i < 8u; ++i)
        assert(dinghy_mock_trs_push(0x80u, (uint8_t)(40u + i)));
    assert(midi_queue_used() == 64u);

    /* TRS has no USB NAK/backpressure path: a ninth event at full capacity
     * increments the producer drop counter. */
    assert(dinghy_mock_trs_push(0x80u, 99u) == 0);
    assert(midi_in_drops == 1u);
    assert(midi_queue_used() == 64u);

    /* The app's LCD_IDLE callback drains the shared queue. The held USB
     * packet can then be retried and accepted after capacity is restored. */
    s760_drawing = 1u;
    s760_lcd_idle();
    s760_drawing = 0u;
    assert(midi_queue_used() == 0u);
    assert(dinghy_mock_usb_ep1_take(16u) == 1);
    assert(midi_queue_used() == 16u);
}

static void test_dinghy_queue_indices_wrap_uint32(void)
{
    uint32_t i;
    reset_fixture();

    /* Start empty just below UINT32_MAX and cross producer-counter rollover. */
    midi_in_read = UINT32_MAX - 15u;
    midi_in_write = UINT32_MAX - 15u;
    assert(midi_queue_used() == 0u);

    for (i = 0u; i < 40u; ++i)
        assert(dinghy_mock_trs_push(0x90u, (uint8_t)(50u + (i % 40u))));
    assert(midi_in_write < midi_in_read);
    assert(midi_queue_used() == 40u);

    s760_drawing = 1u;
    s760_lcd_idle();
    s760_drawing = 0u;
    assert(midi_queue_used() == 0u);
    assert(midi_in_read == midi_in_write);
    assert(midi_rx_seen == 1u);
    assert(last_rx_note == (uint8_t)(50u + (39u % 40u)));

    /* Reuse the wrapped ring slots after the consumer catches up. */
    for (i = 0u; i < 16u; ++i)
        assert(dinghy_mock_usb_ep1_take(1u));
    assert(midi_queue_used() == 16u);
    s760_drawing = 1u;
    s760_lcd_idle();
    s760_drawing = 0u;
    assert(midi_queue_used() == 0u);
    assert(midi_in_read == midi_in_write);
}

static void test_dinghy_queue_producer_refills_during_drain(void)
{
    uint32_t i;
    reset_fixture();
    for (i = 0u; i < 60u; ++i)
        midi_queue_push(0x90u, (uint8_t)(40u + (i % 40u)), 100u);

    /* Each consumer pop frees a slot, then the modeled producer publishes
     * another event before the next midi_get(). This is deterministic
     * interleaving, not a concurrent ISR/memory-ordering proof. */
    midi_interleave_remaining = 4u;
    s760_drawing = 1u;
    s760_lcd_idle();
    s760_drawing = 0u;

    assert(midi_interleave_remaining == 0u);
    assert(midi_queue_used() == 0u);
    assert(midi_in_read == midi_in_write);
    assert(last_rx_note == 72u);
}

int main(void)
{
    test_normal_press_and_release();
    test_short_tap_is_balanced();
    test_forced_release_does_not_retrigger_held_key();
    test_repress_releases_old_activation_first();
    test_active_key_quick_tap_retires_old_before_new_pair();
    test_backup_stop_releases_all_active_notes();
    test_lcd_idle_services_midi_only_during_s760_redraw();
    test_lcd_idle_drains_full_sustained_midi_burst();
    test_dinghy_queue_pressure_usb_backpressure_and_trs_drop();
    test_dinghy_queue_indices_wrap_uint32();
    test_dinghy_queue_producer_refills_during_drain();
    puts("S-760 app key integration tests: PASS");
    return 0;
}
