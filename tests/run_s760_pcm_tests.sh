#!/bin/sh
set -eu
CC=${CC:-cc}
CFLAGS="-std=c99 -Wall -Wextra -Werror -pedantic -O2"
OUT=${TMPDIR:-/tmp}/s760_pcm_test
KEY_OUT=${TMPDIR:-/tmp}/s760_key_state_test
trap 'rm -f "$OUT" "$KEY_OUT"' EXIT HUP INT TERM
$CC $CFLAGS tests/s760_pcm_test.c firmware/common/s760_pcm.c -o "$OUT" -lm
"$OUT"
$CC $CFLAGS tests/s760_key_state_test.c -o "$KEY_OUT"
"$KEY_OUT"
