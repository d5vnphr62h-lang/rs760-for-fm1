#include "../firmware/common/s760_sample_bank.h"

/* Audit-only reservation: not referenced by app_main and not linked into the
 * installable firmware. The real app must place these objects in .pool. */
__attribute__((section(".pool"), aligned(4), used))
s760_sample_bank_t s760_sample_bank_pool_probe;

__attribute__((section(".pool"), aligned(4), used))
s760_audio_runtime_t s760_audio_runtime_pool_probe;
