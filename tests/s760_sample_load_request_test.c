#include "../firmware/common/s760_sample_load_request.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    s760_sample_load_request_t r;
    uint8_t slot = 0xffu;
    uint32_t id = 0u;

    s760_load_request_init(&r);
    assert(r.status == S760_LOAD_IDLE);

    /* Valid boundary slots and duplicate-request rejection. */
    assert(s760_load_request_submit(&r, 0u, 1u));
    assert(r.status == S760_LOAD_PENDING && r.requested_slot == 0u);
    assert(!s760_load_request_submit(&r, 7u, 2u));
    assert(!s760_load_request_begin(&r, NULL, &id));
    assert(s760_load_request_begin(&r, &slot, &id));
    assert(slot == 0u && id == 1u && r.status == S760_LOAD_BUSY);
    assert(!s760_load_request_submit(&r, 7u, 3u));
    s760_load_request_complete(&r, 1, S760_LOAD_ERROR_NONE);
    assert(r.status == S760_LOAD_SUCCEEDED && r.error == S760_LOAD_ERROR_NONE);
    assert(!s760_load_request_begin(&r, &slot, &id));
    assert(s760_load_request_acknowledge(&r));
    assert(r.status == S760_LOAD_IDLE && r.request_id == 0u);

    assert(s760_load_request_submit(&r, 7u, 4u));
    assert(s760_load_request_begin(&r, &slot, &id));
    assert(slot == 7u && id == 4u);
    s760_load_request_complete(&r, 0, S760_LOAD_ERROR_BUSY);
    assert(r.status == S760_LOAD_FAILED && r.error == S760_LOAD_ERROR_BUSY);
    assert(s760_load_request_acknowledge(&r));

    /* Invalid slot and zero request ID fail before the executor starts. */
    assert(!s760_load_request_submit(&r, 8u, 5u));
    assert(r.status == S760_LOAD_FAILED &&
           r.error == S760_LOAD_ERROR_INVALID_SLOT);
    assert(!s760_load_request_begin(&r, &slot, &id));
    assert(s760_load_request_acknowledge(&r));
    assert(!s760_load_request_submit(&r, 1u, 0u));
    assert(r.status == S760_LOAD_FAILED &&
           r.error == S760_LOAD_ERROR_INVALID_SLOT);
    assert(s760_load_request_acknowledge(&r));

    /* Completion outside BUSY is ignored; failure without a code is generic. */
    s760_load_request_complete(&r, 0, S760_LOAD_ERROR_LOAD_FAILED);
    assert(r.status == S760_LOAD_IDLE);
    assert(s760_load_request_submit(&r, 3u, 6u));
    assert(s760_load_request_begin(&r, &slot, &id));
    s760_load_request_complete(&r, 0, S760_LOAD_ERROR_NONE);
    assert(r.status == S760_LOAD_FAILED &&
           r.error == S760_LOAD_ERROR_LOAD_FAILED);
    assert(s760_load_request_acknowledge(&r));

    puts("S-760 sample-load request state tests: PASS");
    return 0;
}
