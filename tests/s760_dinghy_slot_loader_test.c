#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../firmware/common/s760_sample_bank.h"
#include "../firmware/common/s760_pcm_queue.h"
#include "../firmware/common/s760_sample_load_request.h"

#define NSLOT 8u
#define SLOT_SECT 4u
#define SLOT_MAX 16372u
#define SLOTS_AT 0x10000u
#define SLOT_MAGIC 0x544F4C53u
#define STORE_MAGIC 0x30363753u

static uint8_t flash_ok = 1u;
static s760_sample_bank_manager_t s760_sample_banks;
static s760_pcm_queue_t s760_pcm_queue;
static s760_load_request_t s760_load_request;
static uint8_t mock_header[12];
static uint8_t mock_payload[46];
static uint32_t mock_payload_length = sizeof mock_payload;
static int mock_header_read_fails;
static int mock_slot_load_fails;
static int mock_voices_are_silent = 1;
static uint32_t mock_irq_depth;
static uint32_t mock_irq_save_count;
static uint32_t mock_irq_restore_count;

static uint32_t irq_save(void)
{
    uint32_t previous = mock_irq_depth;
    ++mock_irq_depth;
    ++mock_irq_save_count;
    return previous;
}

static void irq_restore(uint32_t state)
{
    assert(mock_irq_depth == state + 1u);
    mock_irq_depth = state;
    ++mock_irq_restore_count;
}

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void make_valid_payload(uint8_t *p)
{
    memset(p, 0, 46u);
    memcpy(p, "S7PG", 4u);
    p[4] = 1u;
    p[5] = 0u;
    put16(p + 6u, 3u);
    put32(p + 8u, 44100u);
    put32(p + 12u, 1u);
    p[16] = 60u;
    put16(p + 18u, S760_SAMPLE_SLOT_FLAGS_SUPPORTED);
    put32(p + 40u, 2u);
    put16(p + 44u, 0x1234u);
}

static void make_outer_header(uint32_t magic, uint32_t length)
{
    memset(mock_header, 0, sizeof mock_header);
    put32(mock_header, magic);
    put32(mock_header + 4u, length);
    put32(mock_header + 8u, 0u); /* CRC is verified by slot_load mock. */
}

static int st_read(uint32_t offset, void *dst, uint32_t length)
{
    assert(offset == SLOTS_AT);
    assert(length == sizeof mock_header);
    if (mock_header_read_fails) return -1;
    memcpy(dst, mock_header, length);
    return 0;
}

/* Mock Dinghy slot_load: success means the outer CRC and exact record length
 * have been accepted; failure models CRC/read rejection after staging writes. */
static int slot_load(uint32_t slot, void *dst, uint32_t length)
{
    assert(slot == 0u);
    if (mock_slot_load_fails) {
        memset(dst, 0xa5, length);
        return -1;
    }
    if (length != mock_payload_length) return -1;
    memcpy(dst, mock_payload, length);
    return 0;
}

static int s760_voices_silent(void)
{
    assert(mock_irq_depth == 1u); /* final voice snapshot must be IRQ-masked */
    return mock_voices_are_silent;
}

#include "../firmware/fm1/s760_dinghy_slot_loader.inc"

static void reset_mocks(void)
{
    flash_ok = 1u;
    s760_load_request_init(&s760_load_request);
    mock_header_read_fails = 0;
    mock_slot_load_fails = 0;
    mock_voices_are_silent = 1;
    mock_irq_depth = 0u;
    mock_irq_save_count = 0u;
    mock_irq_restore_count = 0u;
    mock_payload_length = sizeof mock_payload;
    make_valid_payload(mock_payload);
    make_outer_header(SLOT_MAGIC ^ STORE_MAGIC, mock_payload_length);
}

static const s760_pcm_sample_t *install_initial_active_sample(void)
{
    uint8_t index;
    uint8_t *payload;
    uint32_t generation, capacity;
    s760_sample_bank_init(&s760_sample_banks);
    s760_pcm_queue_init(&s760_pcm_queue);
    assert(s760_sample_bank_begin_load(&s760_sample_banks, &index,
                                       &generation, &payload, &capacity));
    assert(capacity >= sizeof mock_payload);
    make_valid_payload(payload);
    assert(s760_sample_bank_finish_load(&s760_sample_banks, index, generation,
                                        sizeof mock_payload));
    assert(s760_sample_bank_commit(&s760_sample_banks, index, generation, 1, 1));
    return s760_sample_bank_active_sample(&s760_sample_banks);
}

static void assert_active_unchanged(const s760_pcm_sample_t *before,
                                    const int16_t *pcm_before)
{
    const s760_pcm_sample_t *after =
        s760_sample_bank_active_sample(&s760_sample_banks);
    assert(after == before);
    assert(after != NULL);
    assert(after->pcm == pcm_before);
    assert(after->frames == 1u);
    assert(after->sample_rate_hz == 44100u);
    assert(after->pcm[0] == (int16_t)0x1234);
}

int main(void)
{
    const s760_pcm_sample_t *before;
    const int16_t *pcm_before;

    reset_mocks();
    before = install_initial_active_sample();
    assert(s760_request_sample_slot(0u, 100u));
    assert(!s760_request_sample_slot(1u, 101u));
    assert(s760_load_request.status == S760_LOAD_PENDING);
    s760_service_sample_load_request();
    assert(s760_load_request.status == S760_LOAD_SUCCEEDED);
    assert(s760_load_request.request_id == 100u);
    assert(s760_load_request_acknowledge(&s760_load_request));
    before = s760_sample_bank_active_sample(&s760_sample_banks);
    pcm_before = before->pcm;
    mock_irq_save_count = 0u;
    mock_irq_restore_count = 0u;
    assert(s760_load_sample_slot(0u) == 1);
    assert(s760_sample_bank_active_sample(&s760_sample_banks) != before);
    assert(s760_sample_bank_active_sample(&s760_sample_banks)->pcm[0] ==
           (int16_t)0x1234);
    assert(mock_irq_depth == 0u);
    assert(mock_irq_save_count == 1u && mock_irq_restore_count == 1u);

    /* Reinstall a known active bank, then prove every failure leaves it intact. */
    before = s760_sample_bank_active_sample(&s760_sample_banks);
    pcm_before = before->pcm;

    flash_ok = 0u;
    assert(s760_load_sample_slot(0u) == 0);
    assert_active_unchanged(before, pcm_before);
    flash_ok = 1u;

    assert(s760_load_sample_slot(NSLOT) == 0);
    assert_active_unchanged(before, pcm_before);

    mock_header_read_fails = 1;
    assert(s760_load_sample_slot(0u) == 0);
    assert_active_unchanged(before, pcm_before);
    mock_header_read_fails = 0;

    make_outer_header((SLOT_MAGIC ^ STORE_MAGIC) ^ 1u, mock_payload_length);
    assert(s760_load_sample_slot(0u) == 0);
    assert_active_unchanged(before, pcm_before);
    make_outer_header(SLOT_MAGIC ^ STORE_MAGIC, 0u);
    assert(s760_load_sample_slot(0u) == 0);
    assert_active_unchanged(before, pcm_before);
    make_outer_header(SLOT_MAGIC ^ STORE_MAGIC, SLOT_MAX + 1u);
    assert(s760_load_sample_slot(0u) == 0);
    assert_active_unchanged(before, pcm_before);

    reset_mocks();
    mock_slot_load_fails = 1; /* Simulated outer CRC/read rejection. */
    assert(s760_load_sample_slot(0u) == 0);
    assert_active_unchanged(before, pcm_before);
    mock_slot_load_fails = 0;

    reset_mocks();
    mock_payload[0] = 'X'; /* Outer load succeeds, inner S7PG parser rejects. */
    assert(s760_load_sample_slot(0u) == 0);
    assert_active_unchanged(before, pcm_before);

    reset_mocks();
    assert(s760_pcm_queue_note_off(&s760_pcm_queue, 0u, 60u));
    assert(s760_load_sample_slot(0u) == 0);
    assert_active_unchanged(before, pcm_before);
    s760_pcm_queue_init(&s760_pcm_queue);

    mock_voices_are_silent = 0;
    assert(s760_load_sample_slot(0u) == 0);
    assert_active_unchanged(before, pcm_before);

    assert(mock_irq_depth == 0u);
    assert(mock_irq_save_count == mock_irq_restore_count);
    puts("S-760 mocked Dinghy slot-loader end-to-end tests: PASS");
    return 0;
}
