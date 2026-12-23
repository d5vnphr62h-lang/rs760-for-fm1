#!/bin/sh
set -eu
CC=${CC:-cc}
CFLAGS="-std=c99 -Wall -Wextra -Werror -pedantic -O2"
OUT=${TMPDIR:-/tmp}/s760_s7_sysex_test
trap 'rm -f "$OUT"' EXIT HUP INT TERM
$CC $CFLAGS tests/s760_s7_sysex_test.c firmware/common/s760_s7_sysex.c -o "$OUT"
"$OUT"
python3 -m unittest discover -s tests -p test_s760_s7_protocol.py -v
python3 -m py_compile tools/s760_s7_upload.py tests/test_s760_s7_protocol.py
python3 -I tests/s760_s7_validate_parity_fuzz.py
python3 -I tests/test_s760_s7_e2e_parity.py
