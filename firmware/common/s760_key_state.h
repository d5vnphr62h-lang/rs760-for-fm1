#ifndef S760_KEY_STATE_H
#define S760_KEY_STATE_H

#include <stdint.h>

/* Debounced FM-1 key state with edge capture and safe forced note release.
 * A key held across a channel/octave/part change stays suppressed until its
 * next physical release, preventing an unintended Note On on the new route.
 */
#define S760_KEY_MASK 0x07FFFFFFu

typedef struct {
    uint32_t active;
    uint32_t suppressed;
} s760_key_state_t;

typedef struct {
    uint32_t pressed;
    uint32_t released;
    uint32_t short_tap;
    uint32_t retriggered;
} s760_key_events_t;

static inline uint32_t s760_key_state_force_release(s760_key_state_t *state)
{
    uint32_t release;
    if (!state) return 0u;
    release = state->active;
    state->suppressed |= release;
    state->active = 0u;
    return release;
}

/* pressed_edges comes from fm1_input_note_edges(); held_now is fm1_in.notes.
 * A press and release between main-loop passes is returned in both masks,
 * so the caller emits a short, balanced Note On / Note Off pair.
 */
static inline s760_key_events_t s760_key_state_update(
    s760_key_state_t *state, uint32_t held_now, uint32_t pressed_edges)
{
    s760_key_events_t events = {0u, 0u, 0u, 0u};
    if (!state) return events;

    held_now &= S760_KEY_MASK;
    pressed_edges &= S760_KEY_MASK;

    /* A fresh press edge proves the key was released and pressed again,
     * even if both transitions happened between main-loop passes. */
    state->suppressed &= held_now & ~pressed_edges;

    events.pressed = pressed_edges & ~state->suppressed;
    /* A fresh press edge while a key was active means its release and
     * re-press both happened between polls. Retire the old note before
     * the caller starts the new one. */
    events.retriggered = state->active & pressed_edges;
    events.released = (state->active & (~held_now | pressed_edges));
    events.short_tap = events.pressed & ~held_now;
    events.released |= events.short_tap;

    state->active = (state->active & ~events.released) |
                    (events.pressed & held_now);
    return events;
}

#endif
