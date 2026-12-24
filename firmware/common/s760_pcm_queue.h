#ifndef S760_PCM_QUEUE_H
#define S760_PCM_QUEUE_H

#include "s760_pcm.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define S760_PCM_QUEUE_CAPACITY 16u
#define S760_PCM_QUEUE_MAX_DRAIN 16u

typedef enum {
    S760_PCM_CMD_NOTE_ON = 1u,
    S760_PCM_CMD_NOTE_OFF = 2u,
    S760_PCM_CMD_ALL_NOTES_OFF = 3u
} s760_pcm_command_type_t;

typedef struct {
    const s760_pcm_sample_t *sample;
    uint8_t type;
    uint8_t channel;
    uint8_t note;
    uint8_t velocity;
    int8_t pan;
} s760_pcm_command_t;

/* Single producer (main loop), single consumer (audio ISR). The sample
 * descriptor and PCM it references must remain immutable and resident until
 * every queued command and voice using it has retired. */
typedef struct {
    s760_pcm_command_t entries[S760_PCM_QUEUE_CAPACITY];
    volatile uint8_t head;
    volatile uint8_t tail;
    volatile uint8_t resync_requested;
    volatile uint32_t overflow_count;
} s760_pcm_queue_t;

void s760_pcm_queue_init(s760_pcm_queue_t *queue);
int s760_pcm_queue_note_on(s760_pcm_queue_t *queue,
                           const s760_pcm_sample_t *sample,
                           uint8_t channel, uint8_t note,
                           uint8_t velocity, int8_t pan);
int s760_pcm_queue_note_off(s760_pcm_queue_t *queue,
                            uint8_t channel, uint8_t note);
int s760_pcm_queue_all_notes_off(s760_pcm_queue_t *queue);
/* Called only by the audio ISR. Processes at most max_commands. A full queue
 * triggers fail-closed resync: all voices release and queued events are
 * discarded, so stale Note Ons cannot survive an overflow. */
int s760_pcm_queue_is_empty(const s760_pcm_queue_t *queue);
uint32_t s760_pcm_queue_drain(s760_pcm_queue_t *queue,
                              s760_pcm_engine_t *engine,
                              uint32_t max_commands);

#ifdef __cplusplus
}
#endif
#endif
