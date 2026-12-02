#!/usr/bin/env bash
set -euo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
: "${CC:?Set host or Android NDK C compiler}"
: "${OPENCL_INCLUDE:?Set Mesa include directory}"
OUT=${1:?Output executable path}
"$CC" -std=c11 -O2 -Wall -Wextra -Werror -I"$OPENCL_INCLUDE" "$HERE/cache-probe.c" -ldl -o "$OUT"
