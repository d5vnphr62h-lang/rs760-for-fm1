#include "s760_sample_load_request.h"

void s760_load_request_init(s760_load_request_t *r)
{
    if (!r) return;
    r->requested_slot = 0u;
    r->status = S760_LOAD_IDLE;
    r->error = S760_LOAD_ERROR_NONE;
    r->reserved = 0u;
    r->request_id = 0u;
}

int s760_load_request_submit(s760_sample_load_request_t *r, uint32_t slot,
                             uint32_t request_id)
{
    if (!r || r->status != S760_LOAD_IDLE) return 0;
    if (slot >= S760_SAMPLE_LOAD_SLOT_COUNT || request_id == 0u) {
        r->status = S760_LOAD_FAILED;
        r->error = S760_LOAD_ERROR_INVALID_SLOT;
        r->request_id = request_id;
        r->requested_slot = (uint8_t)slot;
        return 0;
    }
    r->requested_slot = (uint8_t)slot;
    r->request_id = request_id;
    r->error = S760_LOAD_ERROR_NONE;
    r->status = S760_LOAD_PENDING;
    return 1;
}

int s760_load_request_begin(s760_sample_load_request_t *r, uint8_t *slot,
                            uint32_t *request_id)
{
    if (!r || !slot || !request_id || r->status != S760_LOAD_PENDING)
        return 0;
    *slot = r->requested_slot;
    *request_id = r->request_id;
    r->status = S760_LOAD_BUSY;
    return 1;
}

void s760_load_request_complete(s760_sample_load_request_t *r, int success,
                                s760_load_error_t error)
{
    if (!r || r->status != S760_LOAD_BUSY) return;
    r->error = success ? S760_LOAD_ERROR_NONE :
        (error == S760_LOAD_ERROR_NONE ? S760_LOAD_ERROR_LOAD_FAILED : (uint8_t)error);
    r->status = success ? S760_LOAD_SUCCEEDED : S760_LOAD_FAILED;
}

int s760_load_request_acknowledge(s760_sample_load_request_t *r)
{
    if (!r || (r->status != S760_LOAD_SUCCEEDED &&
               r->status != S760_LOAD_FAILED)) return 0;
    r->status = S760_LOAD_IDLE;
    r->error = S760_LOAD_ERROR_NONE;
    r->requested_slot = 0u;
    r->request_id = 0u;
    return 1;
}
