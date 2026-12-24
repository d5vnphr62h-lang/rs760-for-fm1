#ifndef S760_SAMPLE_BANK_H
#define S760_SAMPLE_BANK_H
#include "s760_sample_slot.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define S760_SAMPLE_BANK_COUNT 2u
#define S760_SAMPLE_BANK_PAYLOAD_CAPACITY 16372u
#define S760_SAMPLE_BANK_INVALID 0xffu
typedef enum { S760_SAMPLE_BANK_EMPTY=0u, S760_SAMPLE_BANK_LOADING=1u, S760_SAMPLE_BANK_READY=2u, S760_SAMPLE_BANK_ACTIVE=3u } s760_sample_bank_state_t;
typedef struct { uint8_t payload[S760_SAMPLE_BANK_PAYLOAD_CAPACITY]; s760_sample_slot_view_t view; uint32_t generation; uint8_t state; } s760_sample_bank_t;
typedef struct { s760_sample_bank_t banks[S760_SAMPLE_BANK_COUNT]; uint8_t active_index; } s760_sample_bank_manager_t;
void s760_sample_bank_init(s760_sample_bank_manager_t *manager);
int s760_sample_bank_begin_load(s760_sample_bank_manager_t *manager, uint8_t *bank_index, uint32_t *generation, uint8_t **payload, uint32_t *capacity);
int s760_sample_bank_finish_load(s760_sample_bank_manager_t *manager, uint8_t bank_index, uint32_t generation, uint32_t payload_length);
void s760_sample_bank_cancel_load(s760_sample_bank_manager_t *manager, uint8_t bank_index, uint32_t generation);
int s760_sample_bank_commit(s760_sample_bank_manager_t *manager, uint8_t bank_index, uint32_t generation, int queue_empty, int engine_silent);
const s760_pcm_sample_t *s760_sample_bank_active_sample(const s760_sample_bank_manager_t *manager);
#ifdef __cplusplus
}
#endif
#endif
