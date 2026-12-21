#!/bin/sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

CC=${CC:-cc}
BUILD_SHA=$(git rev-parse --short HEAD 2>/dev/null || printf 'working-tree')
HOST=$(uname -srm 2>/dev/null || printf 'unknown-host')
printf 'host=%s\n' "$HOST"
printf 'flags=%s\\n' '-std=c99 -O2 -Wall -Wextra -Werror -pedantic'
"$CC" --version | sed -n '1p'

OUT=${TMPDIR:-/tmp}/s760-pcm-bench-$$
trap 'rm -f "$OUT"' EXIT HUP INT TERM

"$CC" -std=c99 -O2 -Wall -Wextra -Werror -pedantic \
    -DS760_BUILD_SHA=\"$BUILD_SHA\" \
    firmware/common/s760_pcm.c tests/s760_pcm_bench.c -o "$OUT"

"$OUT"
