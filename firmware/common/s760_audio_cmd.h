#ifndef S760_AUDIO_CMD_H
#define S760_AUDIO_CMD_H

#include <stdint.h>

#define S760_AUDIO_CMD_CAPACITY 64u
#define S760_AUDIO_CMD_MASK (S760_AUDIO_CMD_CAPACITY - 1u)
#define S760_AUDIO_CMD_NO_KEY 0xFFu

typedef char s760_audio_cmd_capacity_must_be_power_of_two[
    (S760_AUDIO_CMD_CAPACITY != 0u &&
     (S760_AUDIO_CMD_CAPACITY & (S760_AUDIO_CMD_CAPACITY - 1u)) == 0u) ? 1 : -1];

typedef enum {
    S760_AUDIO_CMD_KEY_ON = 1,
    S760_AUDIO_CMD_KEY_OFF,
    S760_AUDIO_CMD_MIDI_NOTE_ON,
    S760_AUDIO_CMD_MIDI_NOTE_OFF,
    S760_AUDIO_CMD_ALL_NOTES_OFF,
    S760_AUDIO_CMD_ALL_NOTES_OFF_CHANNEL
} s760_audio_cmd_type_t;

typedef struct {
    uint8_t type;
    uint8_t key;
    uint8_t channel;
    uint8_t note;
    uint8_t velocity;
    int8_t pan;
    uint16_t sample_slot;
    uint64_t step_q32; /* computed by main-loop producer, consumed by ISR */
} s760_audio_cmd_t;

/*
 * Single-core SPSC queue: main-loop producer, audio-ISR consumer.
 * LCD_IDLE drains on the same main-loop call stack and is not a second
 * concurrent producer. This is not a multi-core or DMA synchronization API.
 *
 * The 32-bit indices are naturally aligned. The compiler barrier preserves
 * slot-before-index publication; it is not a hardware memory fence.
 */
typedef struct {
    s760_audio_cmd_t slots[S760_AUDIO_CMD_CAPACITY];
    volatile uint32_t write_index;
    volatile uint32_t read_index;
    volatile uint32_t panic_pending;
    volatile uint32_t dropped;
} s760_audio_cmd_queue_t;

/* Call only before audio interrupts are enabled, or with the audio IRQ masked. */
void s760_audio_cmd_queue_reset(s760_audio_cmd_queue_t *queue);

/* Returns 1 on enqueue, 0 when full, -1 for invalid arguments/type. */
int s760_audio_cmd_push(s760_audio_cmd_queue_t *queue,
                        const s760_audio_cmd_t *command);

/* Returns 1 with a command, 0 when empty, -1 for invalid arguments. */
int s760_audio_cmd_pop(s760_audio_cmd_queue_t *queue,
                       s760_audio_cmd_t *command);

/* Audio-ISR consumer: call after draining the queue; returns 1 once when a
 * dropped release requires all-notes-off to be applied last. */
int s760_audio_cmd_take_panic(s760_audio_cmd_queue_t *queue);

#endif
