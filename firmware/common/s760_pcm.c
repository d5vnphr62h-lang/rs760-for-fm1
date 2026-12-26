#include "s760_pcm.h"

#include <limits.h>

static void s760_pcm_zero(void *destination, size_t count)
{
    unsigned char *bytes = (unsigned char *)destination;
    while (count-- != 0u) *bytes++ = 0u;
}

#define Q16_MAX UINT32_C(65535)
#define PAN_FULL 64

/* 2^(n/12) in Q32.32 for n=0..11. */
static const uint64_t semitone_q32[12] = {
    UINT64_C(4294967296), UINT64_C(4550359342), UINT64_C(4820937788),
    UINT64_C(5107605667), UINT64_C(5411319705), UINT64_C(5733093519),
    UINT64_C(6074001000), UINT64_C(6435179895), UINT64_C(6817835604),
    UINT64_C(7223245206), UINT64_C(7652761717), UINT64_C(8107818609)
};

static const uint64_t semitone_down_q32[12] = {
    UINT64_C(4294967296), UINT64_C(4053909305), UINT64_C(3826380858),
    UINT64_C(3611622603), UINT64_C(3408917802), UINT64_C(3217589947),
    UINT64_C(3037000500), UINT64_C(2866546760), UINT64_C(2705659852),
    UINT64_C(2553802834), UINT64_C(2410468894), UINT64_C(2275179671)
};

/* Wrap-safe ordering for live voice ages. Live ages must never span >= 2^31 activations. */
static int age_before(uint32_t a, uint32_t b)
{
    /* The high bit of the modular difference identifies the older age.
     * This avoids an implementation-defined uint32_t-to-int32_t conversion.
     * Live ages must remain less than 2^31 activations apart. */
    return ((a - b) & UINT32_C(0x80000000)) != 0u;
}

#define HANDLE_SLOT_BITS 2u
#define HANDLE_SLOT_MASK ((UINT32_C(1) << HANDLE_SLOT_BITS) - 1u)
#define HANDLE_GENERATION_MASK (UINT32_MAX >> HANDLE_SLOT_BITS)

static s760_voice_handle_t make_handle(uint32_t slot, uint32_t generation)
{
    return (generation << HANDLE_SLOT_BITS) | slot;
}

static int32_t saturate_q15(int64_t value)
{
    if (value > INT16_MAX) return INT16_MAX;
    if (value < INT16_MIN) return INT16_MIN;
    return (int32_t)value;
}

/* Q32 interpolation with C's signed-division truncation toward zero.
 * The product is bounded by the difference of two int16 samples times
 * UINT32_MAX, so its magnitude cannot approach INT64_MIN. */
static int32_t scale_delta_q32(int32_t delta, uint32_t fraction)
{
    int64_t product = (int64_t)delta * fraction;
    if (product < 0) {
        uint64_t magnitude = (uint64_t)(-(product + 1)) + 1u;
        return -(int32_t)(magnitude >> 32);
    }
    return (int32_t)((uint64_t)product >> 32);
}

/* PI32v2 has no 64-bit divide helper. Divide a 64-bit numerator by a
 * 32-bit denominator using a 32-bit restoring loop. 64-bit shifts and
 * multiplies remain supported by the target compiler. */
static uint64_t div_u64_u32(uint64_t numerator,
                            uint32_t denominator,
                            uint32_t *remainder_out)
{
    uint64_t quotient = 0u;
    uint32_t remainder = 0u;
    uint32_t i;
    if (denominator == 0u) {
        if (remainder_out != NULL) *remainder_out = 0u;
        return 0u;
    }
    for (i = 64u; i > 0u; --i) {
        uint32_t carry = remainder >> 31;
        uint32_t bit = (uint32_t)((numerator >> (i - 1u)) & UINT64_C(1));
        remainder = (remainder << 1) | bit;
        quotient <<= 1;
        if (carry != 0u || remainder >= denominator) {
            remainder -= denominator;
            quotient |= UINT64_C(1);
        }
    }
    if (remainder_out != NULL) *remainder_out = remainder;
    return quotient;
}

/* Checked 64 x 32 -> 64 multiplication without division or compiler
 * overflow builtins (the PI32v2 target is C99). */
static int mul_u64_u32_checked(uint64_t value, uint32_t factor, uint64_t *out)
{
    uint64_t low_product, high_product;
    uint32_t carry, high_word;
    if (out == NULL) return 0;
    low_product = (uint64_t)(uint32_t)value * factor;
    high_product = (uint64_t)(uint32_t)(value >> 32) * factor;
    carry = (uint32_t)(low_product >> 32);
    high_word = (uint32_t)high_product;
    if ((high_product >> 32) != 0u || high_word > UINT32_MAX - carry)
        return 0;
    *out = ((uint64_t)(high_word + carry) << 32) | (uint32_t)low_product;
    return 1;
}

int s760_pcm_sample_valid(const s760_pcm_sample_t *s)
{
    if (s == NULL || s->pcm == NULL || s->frames == 0u ||
        s->sample_rate_hz == 0u || s->fine_tune_cents < -100 ||
        s->fine_tune_cents > 100) return 0;
    if (s->loop_enabled &&
        (s->loop_start >= s->loop_end || s->loop_end > s->frames)) return 0;
    return 1;
}

uint64_t s760_pcm_pitch_step(uint32_t source_rate_hz,
                             uint32_t output_rate_hz,
                             uint8_t note,
                             uint8_t root_key,
                             int8_t fine_tune_cents)
{
    int32_t semitones = (int32_t)note - (int32_t)root_key;
    uint32_t octaves, rem;
    uint64_t ratio, step;
    if (source_rate_hz == 0u || output_rate_hz == 0u ||
        fine_tune_cents < -100 || fine_tune_cents > 100 ||
        semitones < -60 || semitones > 60) return 0u;

    if (semitones < 0) {
        uint32_t down = (uint32_t)(-semitones);
        octaves = down / 12u;
        rem = down % 12u;
        ratio = semitone_down_q32[rem];
        if (octaves > 5u) return 0u;
        ratio >>= octaves;
    } else {
        octaves = (uint32_t)semitones / 12u;
        rem = (uint32_t)semitones % 12u;
        ratio = semitone_q32[rem];
        if (octaves > 5u) return 0u;
        ratio <<= octaves;
    }
    /*
     * Second-order fixed-point exp approximation for 2^(cents/1200):
     * exp(x) ~= 1 + x + x^2/2, x = cents*ln(2)/1200.
     * Q30 keeps the maximum +/-100-cent approximation error below 0.5 cent.
     */
    {
        const int64_t q30 = INT64_C(1073741824);
        const int64_t x_q30 = (int64_t)fine_tune_cents * INT64_C(619633);
        const int64_t factor_q30 = q30 + x_q30 + ((x_q30 * x_q30) >> 31);
        const uint64_t factor = (uint64_t)factor_q30;
        ratio = (ratio >> 30) * factor +
                (((ratio & ((UINT64_C(1) << 30) - 1u)) * factor) >> 30);
    }
    /*
     * Compute floor(ratio * source_rate / output_rate) without requiring
     * the intermediate product to fit in uint64_t. Since remainder is
     * strictly below output_rate (uint32_t), remainder*source_rate fits
     * in uint64_t. Check the whole and fractional terms before adding.
     */
    if (ratio == 0u) return 0u;
    {
        uint32_t remainder = 0u;
        const uint64_t whole_ratio =
            div_u64_u32(ratio, output_rate_hz, &remainder);
        const uint64_t fractional =
            div_u64_u32((uint64_t)remainder * source_rate_hz,
                        output_rate_hz, NULL);
        if (!mul_u64_u32_checked(whole_ratio, source_rate_hz, &step))
            return 0u;
        if (step > UINT64_MAX - fractional) return 0u;
        step += fractional;
    }
    return step;
}

void s760_pcm_init(s760_pcm_engine_t *e, uint32_t output_rate_hz, uint32_t release_ms)
{
    if (e == NULL) return;
    s760_pcm_zero(e, sizeof *e);
    e->output_rate_hz = output_rate_hz;
    e->release_ms = release_ms == 0u ? S760_PCM_DEFAULT_RELEASE_MS : release_ms;
}

static int note_on_internal(s760_pcm_engine_t *e,
                     const s760_pcm_sample_t *s,
                     uint8_t channel,
                     uint8_t note,
                     uint8_t velocity,
                     int8_t pan,
                     uint64_t supplied_step)
{
    uint32_t i, chosen = S760_PCM_MAX_VOICES;
    uint32_t oldest_release_age = 0u;
    uint64_t step = supplied_step;
    s760_pcm_voice_t *v;
    if (e == NULL || e->output_rate_hz == 0u || !s760_pcm_sample_valid(s) ||
        velocity == 0u || pan < -64 || pan > 63) return -1;
    if (step == 0u)
        step = s760_pcm_pitch_step(s->sample_rate_hz, e->output_rate_hz,
                                   note, s->root_key, s->fine_tune_cents);
    if (step == 0u) return -1;
    for (i = 0u; i < S760_PCM_MAX_VOICES; ++i) {
        if (!e->voices[i].active) { chosen = i; break; }
        if (e->voices[i].releasing &&
            (chosen == S760_PCM_MAX_VOICES || age_before(e->voices[i].age, oldest_release_age))) {
            chosen = i;
            oldest_release_age = e->voices[i].age;
        }
    }
    if (chosen == S760_PCM_MAX_VOICES) {
        chosen = 0u;
        for (i = 1u; i < S760_PCM_MAX_VOICES; ++i)
            if (age_before(e->voices[i].age, e->voices[chosen].age)) chosen = i;
    }
    v = &e->voices[chosen];
    if (v->active) ++e->voice_steals;
    {
        uint32_t generation = (v->generation + 1u) & HANDLE_GENERATION_MASK;
        if (generation == 0u) generation = 1u;
        s760_pcm_zero(v, sizeof *v);
        v->generation = generation;
    }
    v->sample = s;
    v->step_q32 = step;
    v->note = note;
    v->channel = channel;
    v->velocity = velocity;
    v->pan = pan;
    v->active = 1u;
    v->age = ++e->age_counter;
    v->envelope_q16 = Q16_MAX;
    return (int)chosen;
}

int s760_pcm_note_on(s760_pcm_engine_t *e,
                     const s760_pcm_sample_t *s,
                     uint8_t note,
                     uint8_t velocity,
                     int8_t pan)
{
    return note_on_internal(e, s, 0u, note, velocity, pan, 0u);
}

s760_voice_handle_t s760_pcm_note_on_owned(s760_pcm_engine_t *e,
                     const s760_pcm_sample_t *s,
                     uint8_t channel,
                     uint8_t note,
                     uint8_t velocity,
                     int8_t pan)
{
    int slot;
    if (channel > 15u) return S760_VOICE_HANDLE_INVALID;
    slot = note_on_internal(e, s, channel, note, velocity, pan, 0u);
    if (slot < 0) return S760_VOICE_HANDLE_INVALID;
    return make_handle((uint32_t)slot, e->voices[slot].generation);
}

s760_voice_handle_t s760_pcm_note_on_owned_step(s760_pcm_engine_t *e,
                     const s760_pcm_sample_t *s, uint8_t channel,
                     uint8_t note, uint8_t velocity, int8_t pan,
                     uint64_t step_q32)
{
    int slot;
    if (channel > 15u || step_q32 == 0u) return S760_VOICE_HANDLE_INVALID;
    slot = note_on_internal(e, s, channel, note, velocity, pan, step_q32);
    if (slot < 0) return S760_VOICE_HANDLE_INVALID;
    return make_handle((uint32_t)slot, e->voices[slot].generation);
}

static void begin_release(s760_pcm_engine_t *e, s760_pcm_voice_t *v)
{
    uint64_t total_frames;
    if (v == NULL || !v->active || v->releasing) return;
    total_frames = div_u64_u32((uint64_t)e->output_rate_hz * e->release_ms,
                               1000u, NULL);
    if (total_frames == 0u) total_frames = 1u;
    v->releasing = 1u;
    /* The envelope is at most 65535. If the requested duration is longer,
     * a one-unit decrement is the smallest representable Q16 step. */
    if (v->envelope_q16 == 0u || total_frames >= v->envelope_q16) {
        v->envelope_step_q16 = 1u;
    } else {
        uint32_t frames = (uint32_t)total_frames;
        v->envelope_step_q16 =
            (v->envelope_q16 + frames - 1u) / frames;
        if (v->envelope_step_q16 == 0u) v->envelope_step_q16 = 1u;
    }
}

int s760_pcm_note_off_channel(s760_pcm_engine_t *e, uint8_t channel, uint8_t note)
{
    uint32_t i, chosen = S760_PCM_MAX_VOICES;
    if (e == NULL || e->output_rate_hz == 0u || channel > 15u) return -1;
    for (i = 0u; i < S760_PCM_MAX_VOICES; ++i) {
        s760_pcm_voice_t *v = &e->voices[i];
        if (v->active && !v->releasing && v->channel == channel && v->note == note &&
            (chosen == S760_PCM_MAX_VOICES || age_before(v->age, e->voices[chosen].age)))
            chosen = i;
    }
    if (chosen == S760_PCM_MAX_VOICES) return -1;
    begin_release(e, &e->voices[chosen]);
    return 0;
}

int s760_pcm_note_off_handle(s760_pcm_engine_t *e, s760_voice_handle_t handle)
{
    uint32_t slot, generation;
    s760_pcm_voice_t *v;
    if (e == NULL || e->output_rate_hz == 0u || handle == S760_VOICE_HANDLE_INVALID) return -1;
    slot = handle & HANDLE_SLOT_MASK;
    generation = handle >> HANDLE_SLOT_BITS;
    if (slot >= S760_PCM_MAX_VOICES || generation == 0u) return -1;
    v = &e->voices[slot];
    if (!v->active || v->generation != generation || v->releasing) return -1;
    begin_release(e, v);
    return 0;
}

int s760_pcm_all_notes_off_channel(s760_pcm_engine_t *e, uint8_t channel)
{
    uint32_t i;
    int released = 0;
    if (e == NULL || e->output_rate_hz == 0u || channel > 15u) return -1;
    for (i = 0u; i < S760_PCM_MAX_VOICES; ++i) {
        s760_pcm_voice_t *v = &e->voices[i];
        if (v->active && v->channel == channel && !v->releasing) {
            begin_release(e, v);
            ++released;
        }
    }
    return released;
}

void s760_pcm_note_off(s760_pcm_engine_t *e, uint8_t note)
{
    uint32_t i;
    if (e == NULL || e->output_rate_hz == 0u) return;
    for (i = 0u; i < S760_PCM_MAX_VOICES; ++i)
        if (e->voices[i].active && e->voices[i].note == note)
            begin_release(e, &e->voices[i]);
}

void s760_pcm_all_notes_off(s760_pcm_engine_t *e)
{
    uint32_t i;
    if (e == NULL) return;
    for (i = 0u; i < S760_PCM_MAX_VOICES; ++i)
        if (e->voices[i].active) begin_release(e, &e->voices[i]);
}

int s760_pcm_render(s760_pcm_engine_t *e, int32_t *out, uint32_t frames)
{
    uint32_t f, i;
    if (out == NULL || frames > S760_PCM_MAX_RENDER_FRAMES) return -1;
    s760_pcm_zero(out, (size_t)frames * 2u * sizeof *out);
    if (e == NULL) return 0;
    for (f = 0u; f < frames; ++f) {
        int64_t left = 0, right = 0;
        for (i = 0u; i < S760_PCM_MAX_VOICES; ++i) {
            s760_pcm_voice_t *v = &e->voices[i];
            const s760_pcm_sample_t *s;
            uint32_t index, next, frac;
            int32_t a, b, interpolated;
            int64_t scaled;
            int32_t left_gain, right_gain;
            if (!v->active || v->sample == NULL) continue;
            s = v->sample;
            index = (uint32_t)(v->phase_q32 >> 32);
            if (s->loop_enabled && index >= s->loop_end) {
                uint32_t span = s->loop_end - s->loop_start;
                index = s->loop_start + (uint32_t)((index - s->loop_start) % span);
                v->phase_q32 = ((uint64_t)index << 32) | (v->phase_q32 & UINT64_C(0xffffffff));
            }
            if (index >= s->frames || (s->loop_enabled && index >= s->loop_end)) {
                v->active = 0u;
                continue;
            }
            next = index + 1u;
            if (s->loop_enabled && next >= s->loop_end) next = s->loop_start;
            else if (next >= s->frames) next = index;
            frac = (uint32_t)v->phase_q32;
            a = s->pcm[index];
            b = s->pcm[next];
            interpolated = a + scale_delta_q32(b - a, frac);
            scaled = (int64_t)interpolated * v->velocity;
            scaled = (scaled * v->envelope_q16) / (127 * (int64_t)Q16_MAX);
            left_gain = PAN_FULL - (v->pan > 0 ? v->pan : 0);
            right_gain = PAN_FULL + (v->pan < 0 ? v->pan : 0);
            left += (scaled * left_gain) / PAN_FULL;
            right += (scaled * right_gain) / PAN_FULL;

            if (v->releasing) {
                if (v->envelope_q16 <= v->envelope_step_q16) {
                    v->envelope_q16 = 0u;
                    v->active = 0u;
                } else v->envelope_q16 -= v->envelope_step_q16;
            }
            if (v->active) {
                if (v->phase_q32 > UINT64_MAX - v->step_q32) v->active = 0u;
                else v->phase_q32 += v->step_q32;
            }
        }
        out[(size_t)f * 2u] = saturate_q15(left);
        out[(size_t)f * 2u + 1u] = saturate_q15(right);
    }
    return 0;
}

uint32_t s760_pcm_active_voices(const s760_pcm_engine_t *e)
{
    uint32_t i, count = 0u;
    if (e == NULL) return 0u;
    for (i = 0u; i < S760_PCM_MAX_VOICES; ++i)
        if (e->voices[i].active) ++count;
    return count;
}
