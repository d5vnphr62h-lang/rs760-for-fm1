/*
 * Main-loop-only Dinghy slot loader. Included after s760_voices_silent() in
 * s760_fm1_app.c so it can use the pinned platform.c static storage symbols.
 *
 * This helper is intentionally not wired to a key/button: UI mapping remains
 * unchanged until an explicit control contract is approved.
 */
static int s760_load_sample_slot(uint32_t slot_index)
{
    uint8_t outer_header[S760_SAMPLE_SLOT_OUTER_HEADER_BYTES];
    uint8_t bank_index = S760_SAMPLE_BANK_INVALID;
    uint8_t *staging_payload = NULL;
    uint32_t generation = 0u;
    uint32_t payload_length = 0u;
    uint32_t capacity = 0u;
    uint32_t slot_offset;
    uint32_t irq_state;

    /* All platform storage reads are main-loop operations and fail closed. */
    if (!flash_ok || slot_index >= NSLOT)
        return 0;

    slot_offset = SLOTS_AT + slot_index * SLOT_SECT * 0x1000u;
    if (st_read(slot_offset, outer_header, sizeof outer_header) != 0)
        return 0;
    if (!s760_sample_slot_outer_length(
            outer_header, sizeof outer_header, SLOT_MAGIC ^ STORE_MAGIC,
            SLOT_MAX, &payload_length))
        return 0;

    if (!s760_sample_bank_begin_load(&s760_sample_banks, &bank_index,
                                     &generation, &staging_payload, &capacity))
        return 0;
    if (payload_length > capacity) {
        s760_sample_bank_cancel_load(&s760_sample_banks, bank_index, generation);
        return 0;
    }

    /* slot_load repeats the outer header checks and validates the full CRC.
     * On failure staging may contain garbage; it is never published. */
    if (slot_load(slot_index, staging_payload, payload_length) != 0) {
        s760_sample_bank_cancel_load(&s760_sample_banks, bank_index, generation);
        return 0;
    }
    if (!s760_sample_bank_finish_load(&s760_sample_banks, bank_index,
                                      generation, payload_length)) {
        s760_sample_bank_cancel_load(&s760_sample_banks, bank_index, generation);
        return 0;
    }

    /* The main loop is the sole queue producer, but the audio ISR owns the
     * PCM engine. Mask IRQs only for this short final snapshot + publication;
     * never hold the critical section across flash I/O or parsing. The pinned
     * Dinghy irq_save/restore pair is valid here because this helper is called
     * only from the normal main loop with interrupts enabled. */
    irq_state = irq_save();
    if (!s760_pcm_queue_is_empty(&s760_pcm_queue) || !s760_voices_silent()) {
        irq_restore(irq_state);
        s760_sample_bank_cancel_load(&s760_sample_banks, bank_index, generation);
        return 0;
    }
    if (!s760_sample_bank_commit(&s760_sample_banks, bank_index, generation,
                                 1, 1)) {
        irq_restore(irq_state);
        s760_sample_bank_cancel_load(&s760_sample_banks, bank_index, generation);
        return 0;
    }
    irq_restore(irq_state);
    return 1;
}

/* Request adapter: main-loop-only and deliberately not wired to a control.
 * Call submit from an approved UI action and service from app_main only after
 * the control mapping has been reviewed. The audio ISR never touches this. */
static int s760_request_sample_slot(uint32_t slot_index, uint32_t request_id)
{
    return s760_load_request_submit(&s760_load_request, slot_index, request_id);
}

static void s760_service_sample_load_request(void)
{
    uint8_t slot;
    uint32_t request_id;
    int success;
    if (!s760_load_request_begin(&s760_load_request, &slot, &request_id))
        return;
    (void)request_id; /* retained in state until UI acknowledgement */
    success = s760_load_sample_slot(slot);
    s760_load_request_complete(&s760_load_request, success,
        success ? S760_LOAD_ERROR_NONE : S760_LOAD_ERROR_LOAD_FAILED);
}
