#include "../firmware/common/s760_s7_sysex.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Generic Interspecs v0.3 TV-01. This is deliberately not an S7 v1 frame:
 * v0.3 selects on F0 7D 03; S7 v1 selects on F0 7D 53 37. */
int main(void)
{
    static const uint8_t generic_v03[] = {
        0xF0u, 0x7Du, 0x03u, 0x01u, 0x01u, 0x00u,
        0x01u, 0x10u, 0x20u, 0x18u, 0xF7u
    };
    s760_s7_context_t ctx;
    uint8_t staging[S760_S7_SLOT_BYTES];
    uint8_t reply[S760_S7_FRAME_MAX];
    size_t reply_bytes = 99u;
    int handled;

    s760_s7_init(&ctx, staging, sizeof staging, NULL);
    handled = s760_s7_handle(&ctx, generic_v03, sizeof generic_v03,
                             reply, sizeof reply, &reply_bytes);

    assert(handled == 0);
    assert(reply_bytes == 0u);
    assert(ctx.active == 0u);
    assert(ctx.completed == 0u);
    assert(ctx.received == 0u);
    puts("S7 namespace isolation test passed");
    return 0;
}
