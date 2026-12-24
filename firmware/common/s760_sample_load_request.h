#ifndef S760_SAMPLE_LOAD_REQUEST_H
#define S760_SAMPLE_LOAD_REQUEST_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define S760_SAMPLE_LOAD_SLOT_COUNT 8u

typedef enum {
    S760_LOAD_IDLE = 0u,
    S760_LOAD_PENDING,
    S760_LOAD_BUSY,
    S760_LOAD_SUCCEEDED,
    S760_LOAD_FAILED
} s760_load_status_t;

typedef enum {
    S760_LOAD_ERROR_NONE = 0u,
    S760_LOAD_ERROR_INVALID_SLOT,
    S760_LOAD_ERROR_BUSY,
    S760_LOAD_ERROR_LOAD_FAILED
} s760_load_error_t;

typedef struct {
    uint8_t requested_slot;
    uint8_t status;
    uint8_t error;
    uint8_t reserved;
    uint32_t request_id;
} s760_load_request_t;

/* Main-loop-owned state only. No ISR may access this object. */
void s760_load_request_init(s760_load_request_t *request);
int s760_load_request_submit(s760_load_request_t *request, uint32_t slot,
                             uint32_t request_id);
int s760_load_request_begin(s760_load_request_t *request, uint8_t *slot,
                            uint32_t *request_id);
void s760_load_request_complete(s760_load_request_t *request, int success,
                                s760_load_error_t error);
int s760_load_request_acknowledge(s760_load_request_t *request);

#ifdef __cplusplus
}
#endif
#endif
