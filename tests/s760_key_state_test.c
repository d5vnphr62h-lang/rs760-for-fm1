#include <assert.h>
/* Regression suite also runs under ASan/UBSan in the workflow. */
#include <stdio.h>
#include "../firmware/common/s760_key_state.h"

static void test_normal_press_hold_release(void)
{
    s760_key_state_t s = {0u, 0u};
    s760_key_events_t e;

    e = s760_key_state_update(&s, 1u, 1u);
    assert(e.pressed == 1u && e.released == 0u && s.active == 1u);
    e = s760_key_state_update(&s, 1u, 0u);
    assert(e.pressed == 0u && e.released == 0u && s.active == 1u);
    /* Release and re-press can both occur between loop passes. */
    e = s760_key_state_update(&s, 1u, 1u);
    assert(e.pressed == 1u && e.released == 1u);
    assert(e.short_tap == 0u && e.retriggered == 1u && s.active == 1u);
    e = s760_key_state_update(&s, 0u, 0u);
    assert(e.pressed == 0u && e.released == 1u && s.active == 0u);
}

static void test_short_tap_between_poll_passes(void)
{
    s760_key_state_t s = {0u, 0u};
    s760_key_events_t e = s760_key_state_update(&s, 0u, 1u << 3);
    assert(e.pressed == (1u << 3));
    assert(e.released == (1u << 3));
    assert(e.short_tap == (1u << 3));
    assert(e.retriggered == 0u);
    assert(s.active == 0u);
}

static void test_forced_release_suppresses_held_key(void)
{
    s760_key_state_t s = {0u, 0u};
    s760_key_events_t e;
    uint32_t released;

    e = s760_key_state_update(&s, (1u << 2) | (1u << 5),
                              (1u << 2) | (1u << 5));
    assert(e.pressed == ((1u << 2) | (1u << 5)));
    released = s760_key_state_force_release(&s);
    assert(released == ((1u << 2) | (1u << 5)));
    assert(s.active == 0u);

    e = s760_key_state_update(&s, (1u << 2) | (1u << 5), 0u);
    assert(e.pressed == 0u && e.released == 0u && e.short_tap == 0u && e.retriggered == 0u);

    e = s760_key_state_update(&s, (1u << 5), 0u);
    assert(e.pressed == 0u && e.released == 0u && e.retriggered == 0u);
    assert(e.short_tap == 0u && e.retriggered == 0u);
    assert((s.suppressed & (1u << 2)) == 0u);
    assert((s.suppressed & (1u << 5)) != 0u);

    e = s760_key_state_update(&s, (1u << 2) | (1u << 5), 1u << 2);
    assert(e.pressed == (1u << 2));
    assert(e.released == 0u && e.short_tap == 0u && e.retriggered == 0u);
    assert(s.active == (1u << 2));
}

static void test_release_and_repress_between_poll_passes(void)
{
    s760_key_state_t s = {0u, 0u};
    s760_key_events_t e;
    (void)s760_key_state_update(&s, 1u << 4, 1u << 4);
    assert(s760_key_state_force_release(&s) == (1u << 4));

    e = s760_key_state_update(&s, 1u << 4, 1u << 4);
    assert(e.pressed == (1u << 4));
    assert(e.released == 0u && e.short_tap == 0u && e.retriggered == 0u);
    assert(s.active == (1u << 4));
    assert(s.suppressed == 0u);
}

static void test_mask_and_null_safety(void)
{
    s760_key_state_t s = {0u, 0u};
    s760_key_events_t e;
    e = s760_key_state_update(&s, 0xFFFFFFFFu, 0xFFFFFFFFu);
    assert(e.pressed == S760_KEY_MASK);
    assert(e.released == 0u && e.short_tap == 0u && e.retriggered == 0u);
    assert(s.active == S760_KEY_MASK);
    assert(s760_key_state_force_release(NULL) == 0u);
    e = s760_key_state_update(NULL, 1u, 1u);
    assert(e.pressed == 0u && e.released == 0u);
}

int main(void)
{
    test_normal_press_hold_release();
    test_short_tap_between_poll_passes();
    test_forced_release_suppresses_held_key();
    test_release_and_repress_between_poll_passes();
    test_mask_and_null_safety();
    puts("S-760 key-state tests: PASS");
    return 0;
}
