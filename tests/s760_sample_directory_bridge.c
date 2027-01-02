#include "../firmware/common/s760_sample_directory.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    unsigned char bytes[24u + 64u * 32u + 512u * 28u];
    size_t n;
    FILE *f;
    s760_sample_directory_t parsed;
    s760_sample_directory_result_t result;
    if (argc != 2) return 2;
    f = fopen(argv[1], "rb");
    if (f == NULL) return 3;
    n = fread(bytes, 1u, sizeof bytes, f);
    if (ferror(f) || !feof(f)) { fclose(f); return 4; }
    fclose(f);
    result = s760_sample_directory_parse(bytes, n, &parsed);
    if (result != S760_SAMPLE_DIRECTORY_OK) {
        printf("ERR %d\n", (int)result);
        return 1;
    }
    printf("OK %u %lu %lu %lu %lu\n",
           (unsigned)parsed.sample_count,
           (unsigned long)parsed.page_count,
           (unsigned long)parsed.samples[0].sample_id,
           (unsigned long)parsed.samples[0].total_frames,
           (unsigned long)parsed.pages[parsed.page_count - 1u].first_frame);
    return 0;
}
