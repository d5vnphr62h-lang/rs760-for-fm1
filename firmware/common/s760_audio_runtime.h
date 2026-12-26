#ifndef S760_AUDIO_RUNTIME_H
#define S760_AUDIO_RUNTIME_H

#include <stdint.h>
#include "s760_audio_cmd.h"
#include "s760_pcm.h"

#define S760_AUDIO_RUNTIME_KEYS 27u
#define S760_AUDIO_RUNTIME_SLOTS 8u
/* Bound command-dispatch work per 256-frame ALNK0 block. */
#define S760_AUDIO_RUNTIME_MAX_COMMANDS_PER_BLOCK 16u

typedef struct {
    s760_audio_cmd_queue_t queue;
    s760_pcm_engine_t engine;
    const s760_pcm_sample_t *slots[S760_AUDIO_RUNTIME_SLOTS];
    s760_voice_handle_t key_handles[S760_AUDIO_RUNTIME_KEYS];
    uint8_t key_channels[S760_AUDIO_RUNTIME_KEYS];
    volatile uint32_t active_voice_snapshot;
    volatile uint32_t active_sample_mask_snapshot;
    uint8_t initialized;
} s760_audio_runtime_t;

/* Initialise before the audio interrupt is enabled. Slot descriptors and their
 * PCM storage are immutable for the runtime lifetime; no live slot replacement. */
int s760_audio_runtime_init(s760_audio_runtime_t *runtime,
                            uint32_t output_rate_hz,
                            uint32_t release_ms,
                            const s760_pcm_sample_t *const slots[S760_AUDIO_RUNTIME_SLOTS]);

/* Main-loop producer APIs. They never access the PCM engine or key handles. */
int s760_audio_runtime_key_on(s760_audio_runtime_t *runtime, uint8_t key,
                              uint8_t channel, uint8_t note, uint8_t velocity,
                              int8_t pan, uint16_t sample_slot);
int s760_audio_runtime_key_off(s760_audio_runtime_t *runtime, uint8_t key);
int s760_audio_runtime_midi_on(s760_audio_runtime_t *runtime, uint8_t channel,
                               uint8_t note, uint8_t velocity, int8_t pan,
                               uint16_t sample_slot);
int s760_audio_runtime_midi_off(s760_audio_runtime_t *runtime,
                                uint8_t channel, uint8_t note);
int s760_audio_runtime_all_off(s760_audio_runtime_t *runtime);
int s760_audio_runtime_all_off_channel(s760_audio_runtime_t *runtime,
                                       uint8_t channel);

/* Audio-ISR only: drains commands, applies panic after queued releases, renders,
 * and publishes aligned 32-bit lifecycle snapshots after the block. */
int s760_audio_runtime_render(s760_audio_runtime_t *runtime,
                              int32_t *interleaved_stereo_q15,
                              uint32_t frames);

/* Main-loop readers: snapshots are advisory; combine with queue-empty before
 * flash operations. Never inspect engine or handles from the main loop. */
uint32_t s760_audio_runtime_active_voices(const s760_audio_runtime_t *runtime);
uint32_t s760_audio_runtime_active_sample_mask(const s760_audio_runtime_t *runtime);
int s760_audio_runtime_queue_empty(const s760_audio_runtime_t *runtime);

/* Quiescent slot replacement. The caller supplies an IRQ exclusion pair:
 * enter must prevent the audio ISR from running until exit is called. The
 * main-loop producer must call this synchronously (no other producer may run).
 * The replacement descriptor and its PCM bytes remain caller-owned and must
 * stay immutable until a later successful replacement. Returns 1 on publish,
 * 0 while queued commands or active voices still reference the slot, -1 on
 * invalid input. */
typedef uint32_t (*s760_audio_critical_enter_fn)(void *context);
typedef void (*s760_audio_critical_exit_fn)(void *context, uint32_t state);
int s760_audio_runtime_replace_slot_quiescent(
    s760_audio_runtime_t *runtime, uint16_t slot,
    const s760_pcm_sample_t *sample,
    s760_audio_critical_enter_fn enter_critical,
    s760_audio_critical_exit_fn exit_critical, void *context);

#endif
