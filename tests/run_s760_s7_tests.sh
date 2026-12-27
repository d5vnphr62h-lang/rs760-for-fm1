#!/bin/sh
set -eu
CC=${CC:-cc}
CFLAGS="-std=c99 -Wall -Wextra -Werror -pedantic -O2"
OUT=${TMPDIR:-/tmp}/s760_s7_sysex_test
NAMESPACE_OUT=${TMPDIR:-/tmp}/s760_s7_namespace_test
trap 'rm -f "$OUT" "$NAMESPACE_OUT"' EXIT HUP INT TERM
$CC $CFLAGS tests/s760_s7_sysex_test.c firmware/common/s760_s7_sysex.c -o "$OUT"
"$OUT"
$CC $CFLAGS tests/s760_s7_namespace_test.c firmware/common/s760_s7_sysex.c -o "$NAMESPACE_OUT"
"$NAMESPACE_OUT"
python3 -m unittest discover -s tests -p test_s760_s7_protocol.py -v
python3 -m py_compile tools/s760_s7_upload.py tests/test_s760_s7_protocol.py
