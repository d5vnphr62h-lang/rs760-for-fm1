/*
 * PI32v2 compiler-lowering probe for Dinghy 0.6.1 MIDI ring access.
 *
 * This deliberately models only the queue access idiom found in pinned
 * upstream Dinghy 0.6.1 (zvenson/dinghy commit
 * 14cda7a85d867d9fce7fdc1359b811866cad360e, firmware/src/platform.c and
 * firmware/src/usb.c). It is not vendored platform code and does not prove
 * hardware atomicity, interrupt nesting, or the complete platform build.
 */
#include <stdint.h>

#define S760_MIDI_PROBE_MQ 64u

static uint32_t midi_probe_q[S760_MIDI_PROBE_MQ] __attribute__((aligned(4)));
static volatile uint32_t midi_probe_w;
static volatile uint32_t midi_probe_r;

#define S760_RING_PUBLISH() __asm__ volatile("" ::: "memory")

__attribute__((noinline, used))
int s760_midi_probe_publish(uint32_t packet)
{
    if (midi_probe_w - midi_probe_r < S760_MIDI_PROBE_MQ) {
        midi_probe_q[midi_probe_w % S760_MIDI_PROBE_MQ] = packet;
        S760_RING_PUBLISH();
        midi_probe_w++;
        return 1;
    }
    return 0;
}

__attribute__((noinline, used))
int s760_midi_probe_consume(uint32_t *packet)
{
    if (midi_probe_r == midi_probe_w)
        return 0;
    *packet = midi_probe_q[midi_probe_r % S760_MIDI_PROBE_MQ];
    midi_probe_r++;
    return 1;
}
