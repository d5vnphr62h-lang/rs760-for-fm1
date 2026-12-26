#ifndef S760_PCM_H
#define S760_PCM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef S760_PCM_MAX_VOICES
#define S760_PCM_MAX_VOICES 4u
#endif

/* Voice handles reserve two slot bits; capacities above four are unsupported. */
typedef char s760_pcm_voice_capacity_must_be_1_to_4[
    (S760_PCM_MAX_VOICES >= 1u && S760_PCM_MAX_VOICES <= 4u) ? 1 : -1];

#define S760_PCM_Q32_ONE UINT64_C(0x100000000)
#define S760_PCM_DEFAULT_RELEASE_MS 120u
#define S760_PCM_MAX_RENDER_FRAMES 256u

typedef struct {
    const int16_t *pcm;
    uint32_t frames;
    uint32_t sample_rate_hz;
    uint32_t loop_start;
    uint32_t loop_end; /* Exclusive. */
    uint8_t root_key;
    int8_t fine_tune_cents; /* -100..+100. */
    uint8_t loop_enabled;
} s760_pcm_sample_t;

typedef uint32_t s760_voice_handle_t;
#define S760_VOICE_HANDLE_INVALID UINT32_C(0)

typedef struct {
    uint64_t phase_q32;
    uint64_t step_q32;
    const s760_pcm_sample_t *sample;
    uint32_t age;
    uint32_t generation;
    uint8_t channel;
    uint32_t envelope_q16;
    uint32_t envelope_step_q16;
    uint8_t note;
    uint8_t velocity;
    uint8_t active;
    uint8_t releasing;
    int8_t pan; /* -64 left .. +63 right. */
} s760_pcm_voice_t;

typedef struct {
    s760_pcm_voice_t voices[S760_PCM_MAX_VOICES];
    uint32_t output_rate_hz;
    uint32_t age_counter;
    uint32_t voice_steals;
    uint32_t release_ms;
} s760_pcm_engine_t;

int s760_pcm_sample_valid(const s760_pcm_sample_t *sample);
uint64_t s760_pcm_pitch_step(uint32_t source_rate_hz,
                             uint32_t output_rate_hz,
                             uint8_t note,
                             uint8_t root_key,
                             int8_t fine_tune_cents);
void s760_pcm_init(s760_pcm_engine_t *engine,
                   uint32_t output_rate_hz,
                   uint32_t release_ms);
int s760_pcm_note_on(s760_pcm_engine_t *engine,
                     const s760_pcm_sample_t *sample,
                     uint8_t note,
                     uint8_t velocity,
                     int8_t pan);
/* Ownership-aware API: channel is the zero-based MIDI channel (0..15). */
s760_voice_handle_t s760_pcm_note_on_owned(s760_pcm_engine_t *engine,
                     const s760_pcm_sample_t *sample,
                     uint8_t channel,
                     uint8_t note,
                     uint8_t velocity,
                     int8_t pan);
s760_voice_handle_t s760_pcm_note_on_owned_step(s760_pcm_engine_t *engine,
                     const s760_pcm_sample_t *sample, uint8_t channel,
                     uint8_t note, uint8_t velocity, int8_t pan,
                     uint64_t step_q32);
int s760_pcm_note_off_channel(s760_pcm_engine_t *engine,
                              uint8_t channel,
                              uint8_t note);
int s760_pcm_note_off_handle(s760_pcm_engine_t *engine,
                             s760_voice_handle_t handle);
int s760_pcm_all_notes_off_channel(s760_pcm_engine_t *engine,
                                   uint8_t channel);
/* Legacy compatibility API: note_off releases all matching notes on all channels. */
void s760_pcm_note_off(s760_pcm_engine_t *engine, uint8_t note);
void s760_pcm_all_notes_off(s760_pcm_engine_t *engine);
int s760_pcm_render(s760_pcm_engine_t *engine,
                     int32_t *interleaved_stereo_q15,
                     uint32_t frames);
uint32_t s760_pcm_active_voices(const s760_pcm_engine_t *engine);

#ifdef __cplusplus
}
#endif
#endif
