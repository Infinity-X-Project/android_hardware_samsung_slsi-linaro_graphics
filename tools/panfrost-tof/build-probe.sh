#!/usr/bin/env bash
set -euo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
: "${CC:?Set CC to the Android NDK aarch64-linux-android<API>-clang executable, or host clang for compile checks}"
: "${OPENCL_INCLUDE:?Set OPENCL_INCLUDE to Mesa include directory containing CL/cl.h}"
OUT=${1:-/tmp/panfrost-tof-probe}
"$CC" -std=c11 -O2 -Wall -Wextra -Werror -I"$OPENCL_INCLUDE" \
    "$HERE/probe.c" -ldl -o "$OUT"
printf 'Built %s\n' "$OUT"
