#!/bin/sh
set -eu
CC=${CC:-cc}
CFLAGS="-std=c99 -Wall -Wextra -Werror -pedantic -O2"
OUT=${TMPDIR:-/tmp}/s760_pcm_test
$CC $CFLAGS tests/s760_pcm_test.c firmware/common/s760_pcm.c -o "$OUT" -lm
"$OUT"
