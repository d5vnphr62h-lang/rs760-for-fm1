#include "../firmware/common/s760_pcm.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define BENCH_FRAMES 256u
#define WARMUP_BLOCKS 200u
#define MEASURED_BLOCKS 2000u
#define FIXTURE_FRAMES 4096u

#ifndef S760_BUILD_SHA
#define S760_BUILD_SHA "unknown"
#endif

static int16_t fixture[FIXTURE_FRAMES];
static clock_t durations[MEASURED_BLOCKS];
static int32_t output[BENCH_FRAMES * 2u];

static int compare_clock(const void *lhs, const void *rhs)
{
    const clock_t a = *(const clock_t *)lhs;
    const clock_t b = *(const clock_t *)rhs;
    return (a > b) - (a < b);
}

static void prepare_fixture(void)
{
    uint32_t i;
    for (i = 0u; i < FIXTURE_FRAMES; ++i) {
        const uint32_t value = (i * 97u + 12345u) % 60001u;
        fixture[i] = (int16_t)((int32_t)value - 30000);
    }
}

static int run_case(uint32_t voices)
{
    s760_pcm_engine_t engine;
    s760_pcm_sample_t sample = {
        fixture, FIXTURE_FRAMES, 48000u, 0u, FIXTURE_FRAMES,
        60u, 0, 1u
    };
    uint32_t i, block;
    uint32_t steals_before;
    uint64_t total_ticks = 0u;
    clock_t started, ended;

    s760_pcm_init(&engine, 48000u, 120u);
    for (i = 0u; i < voices; ++i) {
        if (s760_pcm_note_on(&engine, &sample, (uint8_t)(60u + i),
                             100u, (int8_t)((int)i * 8 - 12)) < 0) {
            fprintf(stderr, "failed to initialize voice %u\n", i);
            return 1;
        }
    }

    for (block = 0u; block < WARMUP_BLOCKS; ++block) {
        if (s760_pcm_render(&engine, output, BENCH_FRAMES) != 0) return 1;
    }
    steals_before = engine.voice_steals;

    for (block = 0u; block < MEASURED_BLOCKS; ++block) {
        started = clock();
        if (started == (clock_t)-1) {
            fputs("clock() unavailable\n", stderr);
            return 1;
        }
        if (s760_pcm_render(&engine, output, BENCH_FRAMES) != 0) return 1;
        ended = clock();
        if (ended == (clock_t)-1 || ended < started) {
            fputs("clock() returned an invalid interval\n", stderr);
            return 1;
        }
        durations[block] = ended - started;
        total_ticks += (uint64_t)durations[block];
    }

    qsort(durations, MEASURED_BLOCKS, sizeof durations[0], compare_clock);
    printf("voices=%" PRIu32
           " blocks=%u frames_per_block=%u mean_ticks=%.3f"
           " p99_ticks=%" PRIuMAX " max_ticks=%" PRIuMAX
           " mean_ms=%.6f max_ms=%.6f active_voices=%" PRIu32
           " voice_steals=%" PRIu32 "\n",
           voices, MEASURED_BLOCKS, BENCH_FRAMES,
           (double)total_ticks / (double)MEASURED_BLOCKS,
           (uintmax_t)durations[(MEASURED_BLOCKS * 99u - 1u) / 100u],
           (uintmax_t)durations[MEASURED_BLOCKS - 1u],
           1000.0 * (double)total_ticks /
               ((double)MEASURED_BLOCKS * (double)CLOCKS_PER_SEC),
           1000.0 * (double)durations[MEASURED_BLOCKS - 1u] /
               (double)CLOCKS_PER_SEC,
           s760_pcm_active_voices(&engine),
           engine.voice_steals - steals_before);
    return 0;
}

int main(void)
{
    static const uint32_t cases[] = {0u, 1u, 2u, 4u, 8u};
    size_t i;
    prepare_fixture();
#ifdef __VERSION__
    printf("compiler=%s ", __VERSION__);
#else
    printf("compiler=unknown ");
#endif
    printf("build_sha=%s clock_ticks_per_second=%ld\n",
           S760_BUILD_SHA, (long)CLOCKS_PER_SEC);
    for (i = 0u; i < sizeof cases / sizeof cases[0]; ++i) {
        if (cases[i] > S760_PCM_MAX_VOICES) {
            printf("voices=%" PRIu32 " skipped (configured maximum=%u)\n",
                   cases[i], (unsigned)S760_PCM_MAX_VOICES);
            continue;
        }
        if (run_case(cases[i]) != 0) return 1;
    }
    return 0;
}
