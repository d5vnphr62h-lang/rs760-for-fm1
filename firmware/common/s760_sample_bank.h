#ifndef S760_SAMPLE_BANK_H
#define S760_SAMPLE_BANK_H

#include <stdint.h>
#include "s760_audio_runtime.h"
#include "s760_sample_page.h"

#define S760_SAMPLE_BANK_BUFFER_COUNT (S760_AUDIO_RUNTIME_SLOTS + 1u)
#define S760_SAMPLE_BANK_NONE 0xFFu

typedef union {
    uint32_t alignment;
    uint8_t bytes[S760_SAMPLE_PAGE_MAX_PAYLOAD_BYTES];
} s760_sample_bank_buffer_t;

typedef int (*s760_sample_bank_load_fn)(void *context, uint16_t slot,
                                        uint8_t *destination,
                                        uint32_t capacity,
                                        uint32_t *payload_length);
typedef int (*s760_sample_bank_audio_stopped_fn)(void *context);

/*
 * Main-loop-owned staging/ownership manager. The 9 aligned payload buffers
 * provide 8 resident slot buffers plus one spare staging buffer. A buffer
 * becomes immutable as soon as its parsed descriptor is published to runtime.
 *
 * load_slot must validate the Dinghy outer slot record/CRC and return the
 * exact S7PG payload length. It must only be called while audio_stopped()
 * reports true: Dinghy st_read masks interrupts in 256-byte batches.
 *
 * The bank object is large (~147 KiB); allocate it statically in .pool, not
 * on the firmware stack. No sample bytes are copied during publication.
 */
typedef struct {
    s760_sample_bank_buffer_t buffers[S760_SAMPLE_BANK_BUFFER_COUNT];
    s760_pcm_sample_t samples[S760_SAMPLE_BANK_BUFFER_COUNT];
    uint8_t slot_buffer[S760_AUDIO_RUNTIME_SLOTS];
    uint8_t staging_buffer;
    uint8_t staged_slot;
    uint8_t staged_ready;
    uint16_t staged_sample_index;
    s760_audio_runtime_t *runtime;
    s760_sample_bank_load_fn load_slot;
    s760_sample_bank_audio_stopped_fn audio_stopped;
    s760_audio_critical_enter_fn enter_critical;
    s760_audio_critical_exit_fn exit_critical;
    void *context;
} s760_sample_bank_t;

/* Call in main loop before staging. Existing runtime slot descriptors remain
 * externally owned until that slot is first replaced by this bank. */
int s760_sample_bank_init(s760_sample_bank_t *bank,
                          s760_audio_runtime_t *runtime,
                          s760_sample_bank_load_fn load_slot,
                          s760_sample_bank_audio_stopped_fn audio_stopped,
                          s760_audio_critical_enter_fn enter_critical,
                          s760_audio_critical_exit_fn exit_critical,
                          void *context);

/* Load and validate into a spare buffer. Returns 1 staged, 0 if audio is not
 * stopped, -1 for invalid arguments, load failure, or malformed S7PG data. */
int s760_sample_bank_stage(s760_sample_bank_t *bank, uint16_t slot,
                           uint16_t expected_sample_index);

/* Atomically publish the staged descriptor to the runtime. Returns 1 on
 * publish, 0 while queued commands/voices still reference the target slot,
 * -1 for invalid state. On success the replaced bank-owned buffer becomes
 * the next staging buffer; an externally-owned old descriptor is simply
 * released from runtime ownership and is never modified. */
int s760_sample_bank_publish(s760_sample_bank_t *bank);

#endif
