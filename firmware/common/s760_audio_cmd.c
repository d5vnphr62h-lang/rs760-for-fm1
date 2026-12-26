#include "s760_audio_cmd.h"

#define S760_AUDIO_CMD_PUBLISH() __asm__ volatile("" ::: "memory")

static int is_release_command(uint8_t type)
{
    return type == S760_AUDIO_CMD_KEY_OFF ||
           type == S760_AUDIO_CMD_MIDI_NOTE_OFF ||
           type == S760_AUDIO_CMD_ALL_NOTES_OFF ||
           type == S760_AUDIO_CMD_ALL_NOTES_OFF_CHANNEL;
}

void s760_audio_cmd_queue_reset(s760_audio_cmd_queue_t *queue)
{
    if (queue == 0) return;
    queue->write_index = 0u;
    queue->read_index = 0u;
    queue->panic_pending = 0u;
    queue->dropped = 0u;
    S760_AUDIO_CMD_PUBLISH();
}

int s760_audio_cmd_push(s760_audio_cmd_queue_t *queue,
                        const s760_audio_cmd_t *command)
{
    uint32_t write_index, read_index;

    if (queue == 0 || command == 0 ||
        command->type < S760_AUDIO_CMD_KEY_ON ||
        command->type > S760_AUDIO_CMD_ALL_NOTES_OFF_CHANNEL)
        return -1;

    write_index = queue->write_index;
    read_index = queue->read_index;
    if ((uint32_t)(write_index - read_index) >= S760_AUDIO_CMD_CAPACITY) {
        queue->dropped++;
        if (is_release_command(command->type)) {
            queue->panic_pending = 1u;
            S760_AUDIO_CMD_PUBLISH();
        }
        return 0;
    }

    queue->slots[write_index & S760_AUDIO_CMD_MASK] = *command;
    S760_AUDIO_CMD_PUBLISH();
    queue->write_index = write_index + 1u;
    return 1;
}

int s760_audio_cmd_pop(s760_audio_cmd_queue_t *queue,
                       s760_audio_cmd_t *command)
{
    uint32_t read_index, write_index;

    if (queue == 0 || command == 0)
        return -1;

    read_index = queue->read_index;
    write_index = queue->write_index;
    if (read_index == write_index)
        return 0;

    S760_AUDIO_CMD_PUBLISH();
    *command = queue->slots[read_index & S760_AUDIO_CMD_MASK];
    S760_AUDIO_CMD_PUBLISH();
    queue->read_index = read_index + 1u;
    return 1;
}

int s760_audio_cmd_take_panic(s760_audio_cmd_queue_t *queue)
{
    if (queue == 0 || queue->panic_pending == 0u)
        return 0;
    S760_AUDIO_CMD_PUBLISH();
    queue->panic_pending = 0u;
    return 1;
}
