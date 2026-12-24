#include "s760_pcm_queue.h"

#define QUEUE_MASK (S760_PCM_QUEUE_CAPACITY - 1u)

typedef char queue_capacity_must_be_power_of_two[
    ((S760_PCM_QUEUE_CAPACITY >= 2u) &&
     ((S760_PCM_QUEUE_CAPACITY & (S760_PCM_QUEUE_CAPACITY - 1u)) == 0u)) ? 1 : -1];

#if defined(__GNUC__)
#define S760_QUEUE_BARRIER() __asm__ volatile ("" ::: "memory")
#else
#define S760_QUEUE_BARRIER() do { } while (0)
#endif

void s760_pcm_queue_init(s760_pcm_queue_t *q)
{
    uint32_t i;
    if (q == 0) return;
    q->head = 0u;
    q->tail = 0u;
    q->resync_requested = 0u;
    q->overflow_count = 0u;
    for (i = 0u; i < S760_PCM_QUEUE_CAPACITY; ++i) {
        q->entries[i].sample = 0;
        q->entries[i].type = 0u;
        q->entries[i].channel = 0u;
        q->entries[i].note = 0u;
        q->entries[i].velocity = 0u;
        q->entries[i].pan = 0;
    }
}

static int queue_push(s760_pcm_queue_t *q, const s760_pcm_command_t *cmd)
{
    uint8_t head, next;
    if (q == 0 || cmd == 0 || q->resync_requested) return 0;
    head = q->head;
    next = (uint8_t)((head + 1u) & QUEUE_MASK);
    if (next == q->tail) {
        q->resync_requested = 1u;
        ++q->overflow_count;
        return 0;
    }
    q->entries[head] = *cmd;
    S760_QUEUE_BARRIER();
    q->head = next;
    return 1;
}

int s760_pcm_queue_note_on(s760_pcm_queue_t *q,
                           const s760_pcm_sample_t *sample,
                           uint8_t channel, uint8_t note,
                           uint8_t velocity, int8_t pan)
{
    s760_pcm_command_t cmd;
    if (sample == 0 || channel > 15u || note > 127u ||
        velocity == 0u || velocity > 127u || pan < -64 || pan > 63) return 0;
    cmd.sample = sample;
    cmd.type = S760_PCM_CMD_NOTE_ON;
    cmd.channel = channel;
    cmd.note = note;
    cmd.velocity = velocity;
    cmd.pan = pan;
    return queue_push(q, &cmd);
}

int s760_pcm_queue_note_off(s760_pcm_queue_t *q,
                            uint8_t channel, uint8_t note)
{
    s760_pcm_command_t cmd;
    if (channel > 15u || note > 127u) return 0;
    cmd.sample = 0;
    cmd.type = S760_PCM_CMD_NOTE_OFF;
    cmd.channel = channel;
    cmd.note = note;
    cmd.velocity = 0u;
    cmd.pan = 0;
    return queue_push(q, &cmd);
}

int s760_pcm_queue_all_notes_off(s760_pcm_queue_t *q)
{
    s760_pcm_command_t cmd;
    cmd.sample = 0;
    cmd.type = S760_PCM_CMD_ALL_NOTES_OFF;
    cmd.channel = 0u;
    cmd.note = 0u;
    cmd.velocity = 0u;
    cmd.pan = 0;
    return queue_push(q, &cmd);
}

int s760_pcm_queue_is_empty(const s760_pcm_queue_t *q)
{
    return q == 0 || (q->head == q->tail && q->resync_requested == 0u);
}

uint32_t s760_pcm_queue_drain(s760_pcm_queue_t *q,
                              s760_pcm_engine_t *engine,
                              uint32_t max_commands)
{
    uint32_t processed = 0u;
    if (q == 0 || engine == 0) return 0u;
    if (q->resync_requested) {
        s760_pcm_all_notes_off(engine);
        q->tail = q->head;
        S760_QUEUE_BARRIER();
        q->resync_requested = 0u;
        return 0u;
    }
    if (max_commands > S760_PCM_QUEUE_MAX_DRAIN)
        max_commands = S760_PCM_QUEUE_MAX_DRAIN;
    while (processed < max_commands) {
        uint8_t tail = q->tail;
        s760_pcm_command_t cmd;
        if (tail == q->head) break;
        S760_QUEUE_BARRIER();
        cmd = q->entries[tail];
        q->tail = (uint8_t)((tail + 1u) & QUEUE_MASK);
        switch (cmd.type) {
        case S760_PCM_CMD_NOTE_ON:
            (void)s760_pcm_note_on_owned(engine, cmd.sample, cmd.channel,
                                         cmd.note, cmd.velocity, cmd.pan);
            break;
        case S760_PCM_CMD_NOTE_OFF:
            (void)s760_pcm_note_off_channel(engine, cmd.channel, cmd.note);
            break;
        case S760_PCM_CMD_ALL_NOTES_OFF:
            (void)s760_pcm_all_notes_off_channel(engine, cmd.channel);
            break;
        default:
            s760_pcm_all_notes_off(engine);
            q->tail = q->head;
            return processed + 1u;
        }
        ++processed;
    }
    return processed;
}
