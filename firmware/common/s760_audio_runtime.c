#include "s760_audio_runtime.h"

#include <stddef.h>

static int enqueue(s760_audio_runtime_t *r, uint8_t type, uint8_t key,
                   uint8_t channel, uint8_t note, uint8_t velocity,
                   int8_t pan, uint16_t slot, uint64_t step_q32)
{
    s760_audio_cmd_t cmd;
    if (r == NULL || !r->initialized) return -1;
    cmd.type = type; cmd.key = key; cmd.channel = channel; cmd.note = note;
    cmd.velocity = velocity; cmd.pan = pan; cmd.sample_slot = slot; cmd.step_q32 = step_q32;
    return s760_audio_cmd_push(&r->queue, &cmd);
}

int s760_audio_runtime_init(s760_audio_runtime_t *r, uint32_t rate,
                            uint32_t release_ms,
                            const s760_pcm_sample_t *const slots[S760_AUDIO_RUNTIME_SLOTS])
{
    uint32_t i;
    if (r == NULL || slots == NULL || rate == 0u) return -1;
    for (i = 0u; i < S760_AUDIO_RUNTIME_SLOTS; ++i)
        if (slots[i] != NULL && !s760_pcm_sample_valid(slots[i])) return -1;
    r->initialized = 0u;
    s760_audio_cmd_queue_reset(&r->queue);
    s760_pcm_init(&r->engine, rate, release_ms);
    for (i = 0u; i < S760_AUDIO_RUNTIME_SLOTS; ++i) r->slots[i] = slots[i];
    for (i = 0u; i < S760_AUDIO_RUNTIME_KEYS; ++i) {
        r->key_handles[i] = S760_VOICE_HANDLE_INVALID;
        r->key_channels[i] = 0u;
    }
    r->active_voice_snapshot = 0u;
    r->active_sample_mask_snapshot = 0u;
    r->initialized = 1u;
    return 0;
}

int s760_audio_runtime_key_on(s760_audio_runtime_t *r, uint8_t key,
                              uint8_t channel, uint8_t note, uint8_t velocity,
                              int8_t pan, uint16_t slot)
{
    const s760_pcm_sample_t *sample;
    uint64_t step;
    if (key >= S760_AUDIO_RUNTIME_KEYS || channel > 15u || note > 127u ||
        velocity == 0u || pan < -64 || pan > 63 || slot >= S760_AUDIO_RUNTIME_SLOTS ||
        r == NULL || !r->initialized || r->slots[slot] == NULL) return -1;
    sample = r->slots[slot];
    step = s760_pcm_pitch_step(sample->sample_rate_hz, r->engine.output_rate_hz,
                               note, sample->root_key, sample->fine_tune_cents);
    if (step == 0u) return -1;
    return enqueue(r, S760_AUDIO_CMD_KEY_ON, key, channel, note, velocity, pan, slot, step);
}

int s760_audio_runtime_key_off(s760_audio_runtime_t *r, uint8_t key)
{
    if (key >= S760_AUDIO_RUNTIME_KEYS) return -1;
    return enqueue(r, S760_AUDIO_CMD_KEY_OFF, key, 0u, 0u, 0u, 0, 0u, 0u);
}

int s760_audio_runtime_midi_on(s760_audio_runtime_t *r, uint8_t channel,
                               uint8_t note, uint8_t velocity, int8_t pan,
                               uint16_t slot)
{
    const s760_pcm_sample_t *sample;
    uint64_t step;
    if (channel > 15u || note > 127u || velocity == 0u || pan < -64 || pan > 63 ||
        slot >= S760_AUDIO_RUNTIME_SLOTS || r == NULL || !r->initialized ||
        r->slots[slot] == NULL) return -1;
    sample = r->slots[slot];
    step = s760_pcm_pitch_step(sample->sample_rate_hz, r->engine.output_rate_hz,
                               note, sample->root_key, sample->fine_tune_cents);
    if (step == 0u) return -1;
    return enqueue(r, S760_AUDIO_CMD_MIDI_NOTE_ON, S760_AUDIO_CMD_NO_KEY,
                   channel, note, velocity, pan, slot, step);
}

int s760_audio_runtime_midi_off(s760_audio_runtime_t *r, uint8_t channel, uint8_t note)
{
    if (channel > 15u || note > 127u) return -1;
    return enqueue(r, S760_AUDIO_CMD_MIDI_NOTE_OFF, S760_AUDIO_CMD_NO_KEY,
                   channel, note, 0u, 0, 0u, 0u);
}

int s760_audio_runtime_all_off(s760_audio_runtime_t *r)
{
    return enqueue(r, S760_AUDIO_CMD_ALL_NOTES_OFF, S760_AUDIO_CMD_NO_KEY,
                   0u, 0u, 0u, 0, 0u, 0u);
}

int s760_audio_runtime_all_off_channel(s760_audio_runtime_t *r, uint8_t channel)
{
    if (channel > 15u) return -1;
    return enqueue(r, S760_AUDIO_CMD_ALL_NOTES_OFF_CHANNEL, S760_AUDIO_CMD_NO_KEY,
                   channel, 0u, 0u, 0, 0u, 0u);
}

static void dispatch(s760_audio_runtime_t *r, const s760_audio_cmd_t *cmd)
{
    s760_voice_handle_t handle;
    if (cmd->type == S760_AUDIO_CMD_KEY_ON) {
        if (cmd->key >= S760_AUDIO_RUNTIME_KEYS || cmd->sample_slot >= S760_AUDIO_RUNTIME_SLOTS)
            return;
        handle = r->key_handles[cmd->key];
        if (handle != S760_VOICE_HANDLE_INVALID)
            (void)s760_pcm_note_off_handle(&r->engine, handle);
        handle = s760_pcm_note_on_owned_step(&r->engine, r->slots[cmd->sample_slot],
                                             cmd->channel, cmd->note, cmd->velocity,
                                             cmd->pan, cmd->step_q32);
        r->key_handles[cmd->key] = handle;
        r->key_channels[cmd->key] = cmd->channel;
    } else if (cmd->type == S760_AUDIO_CMD_KEY_OFF) {
        if (cmd->key < S760_AUDIO_RUNTIME_KEYS) {
            handle = r->key_handles[cmd->key];
            if (handle != S760_VOICE_HANDLE_INVALID)
                (void)s760_pcm_note_off_handle(&r->engine, handle);
            r->key_handles[cmd->key] = S760_VOICE_HANDLE_INVALID;
        }
    } else if (cmd->type == S760_AUDIO_CMD_MIDI_NOTE_ON) {
        if (cmd->sample_slot < S760_AUDIO_RUNTIME_SLOTS)
            (void)s760_pcm_note_on_owned_step(&r->engine, r->slots[cmd->sample_slot],
                                              cmd->channel, cmd->note, cmd->velocity,
                                              cmd->pan, cmd->step_q32);
    } else if (cmd->type == S760_AUDIO_CMD_MIDI_NOTE_OFF) {
        (void)s760_pcm_note_off_channel(&r->engine, cmd->channel, cmd->note);
    } else if (cmd->type == S760_AUDIO_CMD_ALL_NOTES_OFF) {
        s760_pcm_all_notes_off(&r->engine);
        {
            uint32_t k;
            for (k = 0u; k < S760_AUDIO_RUNTIME_KEYS; ++k)
                r->key_handles[k] = S760_VOICE_HANDLE_INVALID;
        }
    } else if (cmd->type == S760_AUDIO_CMD_ALL_NOTES_OFF_CHANNEL) {
        (void)s760_pcm_all_notes_off_channel(&r->engine, cmd->channel);
        {
            uint32_t k;
            for (k = 0u; k < S760_AUDIO_RUNTIME_KEYS; ++k)
                if (r->key_channels[k] == cmd->channel)
                    r->key_handles[k] = S760_VOICE_HANDLE_INVALID;
        }
    }
}

int s760_audio_runtime_render(s760_audio_runtime_t *r, int32_t *out, uint32_t frames)
{
    s760_audio_cmd_t cmd;
    uint32_t i, mask = 0u;
    uint32_t commands_processed = 0u;
    int popped, result;
    if (r == NULL || !r->initialized || out == NULL) return -1;
    while (commands_processed < S760_AUDIO_RUNTIME_MAX_COMMANDS_PER_BLOCK &&
           (popped = s760_audio_cmd_pop(&r->queue, &cmd)) == 1) {
        dispatch(r, &cmd);
        ++commands_processed;
    }
    /* A release-overflow panic is applied only after all older queued
     * commands have drained, so later queued Note Ons cannot undo the panic. */
    if (r->queue.read_index == r->queue.write_index &&
        s760_audio_cmd_take_panic(&r->queue)) {
        s760_pcm_all_notes_off(&r->engine);
        for (i = 0u; i < S760_AUDIO_RUNTIME_KEYS; ++i)
            r->key_handles[i] = S760_VOICE_HANDLE_INVALID;
    }
    result = s760_pcm_render(&r->engine, out, frames);
    for (i = 0u; i < S760_PCM_MAX_VOICES; ++i) {
        uint32_t slot;
        const s760_pcm_sample_t *sample;
        if (!r->engine.voices[i].active) continue;
        sample = r->engine.voices[i].sample;
        for (slot = 0u; slot < S760_AUDIO_RUNTIME_SLOTS; ++slot)
            if (sample != NULL && sample == r->slots[slot]) mask |= UINT32_C(1) << slot;
    }
    r->active_voice_snapshot = s760_pcm_active_voices(&r->engine);
    r->active_sample_mask_snapshot = mask;
    return result;
}

int s760_audio_runtime_replace_slot_quiescent(
    s760_audio_runtime_t *r, uint16_t slot, const s760_pcm_sample_t *sample,
    s760_audio_critical_enter_fn enter_critical,
    s760_audio_critical_exit_fn exit_critical, void *context)
{
    uint32_t state, slot_bit;
    int result = 0;
    if (r == NULL || !r->initialized || slot >= S760_AUDIO_RUNTIME_SLOTS ||
        sample == NULL || !s760_pcm_sample_valid(sample) ||
        enter_critical == NULL || exit_critical == NULL)
        return -1;

    /* Exclude the ISR while checking the last completed voice snapshot and
     * queue. The caller is the sole main-loop producer, so no enqueue can race
     * this synchronous transaction. */
    state = enter_critical(context);
    slot_bit = UINT32_C(1) << slot;
    if (r->queue.read_index == r->queue.write_index &&
        r->queue.panic_pending == 0u &&
        (r->active_sample_mask_snapshot & slot_bit) == 0u) {
        r->slots[slot] = sample;
        result = 1;
    }
    exit_critical(context, state);
    return result;
}

uint32_t s760_audio_runtime_active_voices(const s760_audio_runtime_t *r)
{
    return r == NULL ? 0u : r->active_voice_snapshot;
}

uint32_t s760_audio_runtime_active_sample_mask(const s760_audio_runtime_t *r)
{
    return r == NULL ? 0u : r->active_sample_mask_snapshot;
}

int s760_audio_runtime_queue_empty(const s760_audio_runtime_t *r)
{
    if (r == NULL) return 0;
    return r->queue.read_index == r->queue.write_index && r->queue.panic_pending == 0u;
}
