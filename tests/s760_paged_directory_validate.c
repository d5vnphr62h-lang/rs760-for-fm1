#include "s760_sample_directory.h"

#include <stdio.h>
#include <stdint.h>

#define MAX_DIRECTORY_BYTES (S760_SAMPLE_DIRECTORY_HEADER_BYTES + \
    S760_SAMPLE_DIRECTORY_MAX_SAMPLES * S760_SAMPLE_DIRECTORY_SAMPLE_ENTRY_BYTES + \
    S760_SAMPLE_DIRECTORY_MAX_PAGES * S760_SAMPLE_DIRECTORY_PAGE_ENTRY_BYTES)

static uint8_t directory_bytes[MAX_DIRECTORY_BYTES];
static s760_sample_directory_t parsed_directory;

int main(int argc, char **argv)
{
    FILE *input;
    size_t length;
    int extra;
    s760_sample_directory_result_t result;

    if (argc != 2) return 2;
    input = fopen(argv[1], "rb");
    if (input == NULL) return 2;
    length = fread(directory_bytes, 1u, sizeof directory_bytes, input);
    extra = fgetc(input);
    if (ferror(input) || extra != EOF) {
        fclose(input);
        return 2;
    }
    fclose(input);

    result = s760_sample_directory_parse(directory_bytes, length,
                                         &parsed_directory);
    if (result != S760_SAMPLE_DIRECTORY_OK) {
        fprintf(stderr, "S7DR parser rejected generated directory: %d\n",
                (int)result);
        return 1;
    }
    printf("S7DR C parser: PASS samples=%u pages=%u\n",
           (unsigned)parsed_directory.sample_count,
           (unsigned)parsed_directory.page_count);
    return 0;
}
