#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include "s760_audio_cmd.h"

static s760_audio_cmd_t command(uint8_t type, uint8_t key, uint8_t note)
{
    s760_audio_cmd_t value = {0};
    value.type = type;
    value.key = key;
    value.channel = 2u;
    value.note = note;
    value.velocity = 100u;
    value.pan = -7;
    value.sample_slot = 3u;
    value.step_q32 = UINT64_C(0x123456789ABCDEF0);
    return value;
}

static void test_fifo_and_payload(void)
{
    s760_audio_cmd_queue_t queue = {0};
    s760_audio_cmd_t in = command(S760_AUDIO_CMD_KEY_ON, 4u, 60u);
    s760_audio_cmd_t out;

    s760_audio_cmd_queue_reset(&queue);
    assert(s760_audio_cmd_pop(&queue, &out) == 0);
    assert(s760_audio_cmd_push(&queue, &in) == 1);
    in = command(S760_AUDIO_CMD_MIDI_NOTE_OFF, S760_AUDIO_CMD_NO_KEY, 64u);
    assert(s760_audio_cmd_push(&queue, &in) == 1);
    assert(s760_audio_cmd_pop(&queue, &out) == 1);
    assert(out.type == S760_AUDIO_CMD_KEY_ON);
    assert(out.key == 4u && out.note == 60u && out.channel == 2u);
    assert(out.velocity == 100u && out.pan == -7 && out.sample_slot == 3u);
    assert(out.step_q32 == UINT64_C(0x123456789ABCDEF0));
    assert(s760_audio_cmd_pop(&queue, &out) == 1);
    assert(out.type == S760_AUDIO_CMD_MIDI_NOTE_OFF && out.note == 64u);
    assert(s760_audio_cmd_pop(&queue, &out) == 0);
}

static void test_full_queue_and_release_panic(void)
{
    s760_audio_cmd_queue_t queue = {0};
    s760_audio_cmd_t in = command(S760_AUDIO_CMD_KEY_ON, 1u, 60u);
    s760_audio_cmd_t out;
    uint32_t i;

    s760_audio_cmd_queue_reset(&queue);
    for (i = 0u; i < S760_AUDIO_CMD_CAPACITY; ++i) {
        in.note = (uint8_t)(60u + (i & 7u));
        assert(s760_audio_cmd_push(&queue, &in) == 1);
    }
    assert(s760_audio_cmd_push(&queue, &in) == 0);
    assert(queue.dropped == 1u);
    assert(s760_audio_cmd_take_panic(&queue) == 0);

    in.type = S760_AUDIO_CMD_KEY_OFF;
    assert(s760_audio_cmd_push(&queue, &in) == 0);
    assert(queue.dropped == 2u);
    for (i = 0u; i < S760_AUDIO_CMD_CAPACITY; ++i)
        assert(s760_audio_cmd_pop(&queue, &out) == 1);
    assert(s760_audio_cmd_pop(&queue, &out) == 0);
    assert(s760_audio_cmd_take_panic(&queue) == 1);
    assert(s760_audio_cmd_take_panic(&queue) == 0);
}

static void test_wraparound(void)
{
    s760_audio_cmd_queue_t queue = {0};
    s760_audio_cmd_t in = command(S760_AUDIO_CMD_MIDI_NOTE_ON, S760_AUDIO_CMD_NO_KEY, 60u);
    s760_audio_cmd_t out;
    uint32_t i;

    s760_audio_cmd_queue_reset(&queue);
    queue.write_index = UINT32_MAX - 1u;
    queue.read_index = UINT32_MAX - 1u;
    for (i = 0u; i < 4u; ++i) {
        in.note = (uint8_t)(60u + i);
        assert(s760_audio_cmd_push(&queue, &in) == 1);
    }
    for (i = 0u; i < 4u; ++i) {
        assert(s760_audio_cmd_pop(&queue, &out) == 1);
        assert(out.note == (uint8_t)(60u + i));
    }
    assert(queue.write_index == 2u);
    assert(queue.read_index == 2u);
}

static void test_invalid_arguments(void)
{
    s760_audio_cmd_queue_t queue = {0};
    s760_audio_cmd_t in = command(0u, 0u, 60u);
    s760_audio_cmd_t out;

    assert(s760_audio_cmd_push(NULL, &in) == -1);
    assert(s760_audio_cmd_push(&queue, NULL) == -1);
    assert(s760_audio_cmd_push(&queue, &in) == -1);
    assert(s760_audio_cmd_pop(NULL, &out) == -1);
    assert(s760_audio_cmd_pop(&queue, NULL) == -1);
    assert(s760_audio_cmd_take_panic(NULL) == 0);
}

int main(void)
{
    test_fifo_and_payload();
    test_full_queue_and_release_panic();
    test_wraparound();
    test_invalid_arguments();
    return 0;
}
