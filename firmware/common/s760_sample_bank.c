#include "s760_sample_bank.h"

#include <stddef.h>

static uint8_t find_free_buffer(const s760_sample_bank_t *bank)
{
    uint32_t i, slot;
    for (i = 0u; i < S760_SAMPLE_BANK_BUFFER_COUNT; ++i) {
        int used = 0;
        if (bank->staging_buffer == i) continue;
        for (slot = 0u; slot < S760_AUDIO_RUNTIME_SLOTS; ++slot) {
            if (bank->slot_buffer[slot] == i) {
                used = 1;
                break;
            }
        }
        if (!used) return (uint8_t)i;
    }
    return S760_SAMPLE_BANK_NONE;
}

int s760_sample_bank_init(s760_sample_bank_t *bank,
                          s760_audio_runtime_t *runtime,
                          s760_sample_bank_load_fn load_slot,
                          s760_sample_bank_audio_stopped_fn audio_stopped,
                          s760_audio_critical_enter_fn enter_critical,
                          s760_audio_critical_exit_fn exit_critical,
                          void *context)
{
    uint32_t i;
    if (bank == NULL || runtime == NULL || !runtime->initialized ||
        load_slot == NULL || audio_stopped == NULL ||
        enter_critical == NULL || exit_critical == NULL)
        return -1;
    bank->runtime = runtime;
    bank->load_slot = load_slot;
    bank->audio_stopped = audio_stopped;
    bank->enter_critical = enter_critical;
    bank->exit_critical = exit_critical;
    bank->context = context;
    bank->staging_buffer = S760_SAMPLE_BANK_NONE;
    bank->staged_slot = S760_SAMPLE_BANK_NONE;
    bank->staged_sample_index = 0u;
    bank->staged_ready = 0u;
    for (i = 0u; i < S760_AUDIO_RUNTIME_SLOTS; ++i)
        bank->slot_buffer[i] = S760_SAMPLE_BANK_NONE;
    return 0;
}

int s760_sample_bank_stage(s760_sample_bank_t *bank, uint16_t slot,
                           uint16_t expected_sample_index)
{
    uint8_t buffer_index;
    uint32_t payload_length = 0u;
    s760_pcm_sample_t parsed;
    if (bank == NULL || bank->runtime == NULL ||
        slot >= S760_AUDIO_RUNTIME_SLOTS || bank->load_slot == NULL ||
        bank->audio_stopped == NULL)
        return -1;
    if (bank->staged_ready) return -1;
    if (!bank->audio_stopped(bank->context)) return 0;

    buffer_index = find_free_buffer(bank);
    if (buffer_index == S760_SAMPLE_BANK_NONE) return -1;
    bank->staging_buffer = buffer_index;
    if (bank->load_slot(bank->context, slot,
                        bank->buffers[buffer_index].bytes,
                        S760_SAMPLE_PAGE_MAX_PAYLOAD_BYTES,
                        &payload_length) != 0) {
        bank->staging_buffer = S760_SAMPLE_BANK_NONE;
        return -1;
    }
    if (payload_length > S760_SAMPLE_PAGE_MAX_PAYLOAD_BYTES ||
        s760_sample_page_parse(bank->buffers[buffer_index].bytes,
                               payload_length, expected_sample_index,
                               &parsed, NULL) != 0) {
        bank->staging_buffer = S760_SAMPLE_BANK_NONE;
        return -1;
    }
    bank->samples[buffer_index] = parsed;
    bank->staged_slot = (uint8_t)slot;
    bank->staged_sample_index = expected_sample_index;
    bank->staged_ready = 1u;
    return 1;
}

int s760_sample_bank_publish(s760_sample_bank_t *bank)
{
    uint8_t old_buffer, new_buffer, slot;
    int result;
    if (bank == NULL || bank->runtime == NULL || !bank->staged_ready ||
        bank->staging_buffer == S760_SAMPLE_BANK_NONE ||
        bank->staged_slot >= S760_AUDIO_RUNTIME_SLOTS)
        return -1;
    slot = bank->staged_slot;
    old_buffer = bank->slot_buffer[slot];
    new_buffer = bank->staging_buffer;
    result = s760_audio_runtime_replace_slot_quiescent(
        bank->runtime, slot, &bank->samples[new_buffer],
        bank->enter_critical, bank->exit_critical, bank->context);
    if (result != 1) return result;

    bank->slot_buffer[slot] = new_buffer;
    bank->staging_buffer = old_buffer;
    bank->staged_slot = S760_SAMPLE_BANK_NONE;
    bank->staged_ready = 0u;
    return 1;
}
