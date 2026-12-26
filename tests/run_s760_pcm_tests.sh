#!/bin/sh
set -eu
CC=${CC:-cc}
CFLAGS="-std=c99 -Wall -Wextra -Werror -pedantic -O2"
OUT=${TMPDIR:-/tmp}/s760_pcm_test
KEY_OUT=${TMPDIR:-/tmp}/s760_key_state_test
APP_OUT=${TMPDIR:-/tmp}/s760_app_key_test
FMT_OUT=${TMPDIR:-/tmp}/s760_format_test
CMD_OUT=${TMPDIR:-/tmp}/s760_audio_cmd_test
PAGE_OUT=${TMPDIR:-/tmp}/s760_sample_page_test
RUNTIME_OUT=${TMPDIR:-/tmp}/s760_audio_runtime_test
BANK_OUT=${TMPDIR:-/tmp}/s760_sample_bank_test
trap 'rm -f "$OUT" "$KEY_OUT" "$APP_OUT" "$FMT_OUT" "$CMD_OUT" "$PAGE_OUT" "$RUNTIME_OUT" "$BANK_OUT"' EXIT HUP INT TERM
$CC $CFLAGS tests/s760_pcm_test.c firmware/common/s760_pcm.c -o "$OUT" -lm
"$OUT"
$CC $CFLAGS tests/s760_key_state_test.c -o "$KEY_OUT"
"$KEY_OUT"
$CC $CFLAGS -Wno-unused-function -Ifirmware/common tests/s760_app_key_test.c firmware/common/s760_audio_runtime.c firmware/common/s760_audio_cmd.c firmware/common/s760_pcm.c -o "$APP_OUT"
$CC $CFLAGS tests/s760_format_test.c -o "$FMT_OUT"
"$FMT_OUT"
$CC $CFLAGS -Ifirmware/common tests/s760_audio_cmd_test.c firmware/common/s760_audio_cmd.c -o "$CMD_OUT"
"$CMD_OUT"
$CC $CFLAGS -Ifirmware/common tests/s760_sample_page_test.c firmware/common/s760_sample_page.c firmware/common/s760_pcm.c -o "$PAGE_OUT"
"$PAGE_OUT"
"$CC" $CFLAGS -Ifirmware/common tests/s760_audio_runtime_test.c firmware/common/s760_audio_runtime.c firmware/common/s760_audio_cmd.c firmware/common/s760_pcm.c -o "$RUNTIME_OUT"
"$RUNTIME_OUT"
"$CC" $CFLAGS -Ifirmware/common tests/s760_sample_bank_test.c firmware/common/s760_sample_bank.c firmware/common/s760_audio_runtime.c firmware/common/s760_audio_cmd.c firmware/common/s760_sample_page.c firmware/common/s760_pcm.c -o "$BANK_OUT"
"$BANK_OUT"
python3 tests/test_s760_sample_pack.py
"$APP_OUT"
