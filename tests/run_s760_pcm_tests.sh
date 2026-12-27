#!/bin/sh
set -eu
CC=${CC:-cc}
CFLAGS="-std=c99 -Wall -Wextra -Werror -pedantic -O2"
OUT=${TMPDIR:-/tmp}/s760_pcm_test
KEY_OUT=${TMPDIR:-/tmp}/s760_key_state_test
APP_OUT=${TMPDIR:-/tmp}/s760_app_key_test
APP_SILENT_OUT=${TMPDIR:-/tmp}/s760_app_key_test_silent
PAGE_OUT=${TMPDIR:-/tmp}/s760_sample_page_test
SLOT_OUT=${TMPDIR:-/tmp}/s760_sample_slot_test
DIRECTORY_OUT=${TMPDIR:-/tmp}/s760_sample_directory_test
CACHE_OUT=${TMPDIR:-/tmp}/s760_sample_page_cache_test
CACHE_IRQ_OUT=${TMPDIR:-/tmp}/s760_sample_page_cache_irq_test
QUEUE_OUT=${TMPDIR:-/tmp}/s760_pcm_queue_test
BANK_OUT=${TMPDIR:-/tmp}/s760_sample_bank_test
REQUEST_OUT=${TMPDIR:-/tmp}/s760_sample_load_request_test
PREFETCH_OUT=${TMPDIR:-/tmp}/s760_sample_prefetch_test
PAGE_REQUEST_OUT=${TMPDIR:-/tmp}/s760_page_request_queue_test
CONSUMER_OUT=${TMPDIR:-/tmp}/s760_sample_page_request_consumer_test
S7BC_OUT=${TMPDIR:-/tmp}/s760_s7bc_test
LOADER_OUT=${TMPDIR:-/tmp}/s760_dinghy_slot_loader_test
trap 'rm -f "$OUT" "$KEY_OUT" "$APP_OUT" "$APP_SILENT_OUT" "$PAGE_OUT" "$SLOT_OUT" "$DIRECTORY_OUT" "$CACHE_OUT" "$CACHE_IRQ_OUT" "$QUEUE_OUT" "$BANK_OUT" "$REQUEST_OUT" "$LOADER_OUT" "$PREFETCH_OUT" "$PAGE_REQUEST_OUT" "$CONSUMER_OUT" "$S7BC_OUT"' EXIT HUP INT TERM
$CC $CFLAGS tests/s760_dinghy_slot_loader_test.c firmware/common/s760_sample_bank.c firmware/common/s760_sample_slot.c firmware/common/s760_pcm_queue.c firmware/common/s760_pcm.c firmware/common/s760_sample_load_request.c -o "$LOADER_OUT" -lm
"$LOADER_OUT"
$CC $CFLAGS tests/s760_sample_bank_test.c firmware/common/s760_sample_bank.c firmware/common/s760_sample_slot.c -o "$BANK_OUT"
"$BANK_OUT"
$CC $CFLAGS tests/s760_sample_load_request_test.c firmware/common/s760_sample_load_request.c -o "$REQUEST_OUT"
"$REQUEST_OUT"
$CC $CFLAGS tests/s760_pcm_test.c firmware/common/s760_pcm.c -o "$OUT" -lm
$CC $CFLAGS tests/s760_pcm_queue_test.c firmware/common/s760_pcm_queue.c firmware/common/s760_pcm.c -o "$QUEUE_OUT" -lm
"$QUEUE_OUT"
"$OUT"
$CC $CFLAGS tests/s760_key_state_test.c -o "$KEY_OUT"
"$KEY_OUT"
$CC $CFLAGS -Wno-unused-function tests/s760_app_key_test.c firmware/common/s760_pcm_queue.c firmware/common/s760_pcm.c firmware/common/s760_sample_bank.c firmware/common/s760_sample_slot.c firmware/common/s760_sample_load_request.c -o "$APP_OUT" -lm
$CC $CFLAGS -Wno-unused-function -DS760_PCM_PLAYBACK_ENABLED=0 tests/s760_app_key_test.c firmware/common/s760_pcm_queue.c firmware/common/s760_pcm.c firmware/common/s760_sample_bank.c firmware/common/s760_sample_slot.c firmware/common/s760_sample_load_request.c -o "$APP_SILENT_OUT" -lm
$CC $CFLAGS tests/s760_sample_page_test.c firmware/common/s760_sample_page.c -o "$PAGE_OUT"
"$PAGE_OUT"
$CC $CFLAGS tests/s760_sample_prefetch_test.c firmware/common/s760_sample_prefetch.c firmware/common/s760_sample_page.c -o "$PREFETCH_OUT"
$CC $CFLAGS tests/s760_page_request_queue_test.c firmware/common/s760_page_request_queue.c -o "$PAGE_REQUEST_OUT"
$CC $CFLAGS tests/s760_sample_page_request_consumer_test.c firmware/common/s760_sample_page_request_consumer.c firmware/common/s760_sample_page_cache.c firmware/common/s760_page_request_queue.c firmware/common/s760_sample_directory.c -o "$CONSUMER_OUT"
"$CONSUMER_OUT"
"$PAGE_REQUEST_OUT"
"$PREFETCH_OUT"
$CC $CFLAGS tests/s760_sample_slot_test.c firmware/common/s760_sample_slot.c -o "$SLOT_OUT"
"$SLOT_OUT"
$CC $CFLAGS tests/s760_sample_directory_test.c firmware/common/s760_sample_directory.c -o "$DIRECTORY_OUT"
"$DIRECTORY_OUT"
$CC $CFLAGS tests/s760_s7bc_test.c firmware/common/s760_s7bc.c firmware/common/s760_sample_directory.c -o "$S7BC_OUT"
"$S7BC_OUT"
$CC $CFLAGS tests/s760_sample_page_cache_test.c firmware/common/s760_sample_page_cache.c -o "$CACHE_OUT"
"$CACHE_OUT"
$CC $CFLAGS -DS760_PAGE_CACHE_FM1_TARGET=1 -Itests/fakes tests/s760_sample_page_cache_irq_test.c firmware/common/s760_sample_page_cache.c -o "$CACHE_IRQ_OUT"
"$CACHE_IRQ_OUT"
python3 tests/test_s760_sample_pack.py
python3 tests/test_s760_pack_parser_parity.py
python3 tests/test_s760_sample_directory_parity.py
"$APP_OUT"
"$APP_SILENT_OUT"
