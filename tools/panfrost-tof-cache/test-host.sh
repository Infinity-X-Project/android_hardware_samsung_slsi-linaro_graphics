#!/usr/bin/env bash
set -euo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
MESA=${1:?Mesa source directory}; CC=${CC:-cc}
W=$(mktemp -d); trap 'rm -rf -- "$W"' EXIT
FLAGS=(-std=c11 -Wall -Wextra -Werror -I"$MESA/include")
"$CC" "${FLAGS[@]}" -shared -fPIC "$HERE/test-provider.c" -o "$W/provider.so"
"$CC" "${FLAGS[@]}" -shared -fPIC "-DTOF_LOADER_PATH=\"$W/provider.so\"" \
    "$HERE/../panfrost-mali-compat/mali-opencl.c" -Wl,--no-undefined \
    -Wl,--version-script="$HERE/../panfrost-mali-compat/exports.map" -ldl -pthread -o "$W/bridge.so"
CC="$CC" OPENCL_INCLUDE="$MESA/include" bash "$HERE/build-probe.sh" "$W/probe"
printf '__kernel void example(void) {}\n' > "$W/00.cl"
printf '00.cl\texample\n' > "$W/kernels.tsv"
bash "$HERE/run-suite.sh" "$W/probe" "$W/bridge.so" gpu 0 "$W"
if TOF_TEST_ACCEPT_INVALID=1 "$W/probe" "$W/bridge.so" gpu 0 "$W/00.cl" '' example; then exit 1; fi
if TOF_TEST_BUILD_FAILURE=1 "$W/probe" "$W/bridge.so" gpu 0 "$W/00.cl" '' example; then exit 1; fi
if "$W/probe" "$W/missing.so" gpu 0 "$W/00.cl" '' example; then exit 1; fi
if "$W/probe" "$W/bridge.so" gpu 1 "$W/00.cl" '' example; then exit 1; fi
echo 'PASS: synthetic cache round trip and failure paths (not GPU execution)'
