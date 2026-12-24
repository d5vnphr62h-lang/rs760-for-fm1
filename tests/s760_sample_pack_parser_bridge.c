#include "../firmware/common/s760_sample_slot.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

int main(int argc, char **argv)
{
    FILE *f;
    long size;
    uint8_t *payload;
    s760_sample_slot_view_t view;
    size_t got;

    if (argc != 2) return 2;
    f = fopen(argv[1], "rb");
    if (f == NULL) return 3;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 4; }
    size = ftell(f);
    if (size < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 5; }
    payload = (uint8_t *)malloc((size_t)size);
    if (payload == NULL) { fclose(f); return 6; }
    got = fread(payload, 1u, (size_t)size, f);
    fclose(f);
    if (got != (size_t)size) { free(payload); return 7; }

    if (s760_sample_slot_parse(payload, (size_t)size, &view) != S760_SAMPLE_SLOT_OK) {
        free(payload);
        return 8;
    }
    if (view.sample_index != 7u ||
        view.pcm_sample.sample_rate_hz != 44100u ||
        view.pcm_sample.frames != 4u ||
        view.pcm_sample.root_key != 60u ||
        view.flags != S760_SAMPLE_SLOT_FLAGS_SUPPORTED ||
        view.pcm_sample.loop_enabled != 0u ||
        (uint16_t)view.pcm_sample.pcm[0] != 0x1234u ||
        (uint16_t)view.pcm_sample.pcm[1] != 0xFEDCu ||
        (uint16_t)view.pcm_sample.pcm[2] != 0x0001u ||
        (uint16_t)view.pcm_sample.pcm[3] != 0x8000u) {
        free(payload);
        return 9;
    }
    free(payload);
    puts("S7PG Python packer -> C parser parity: PASS");
    return 0;
}
