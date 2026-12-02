#!/usr/bin/env bash
set -euo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
MESA=${1:?Path to Mesa source}; CC=${CC:-cc}
W=$(mktemp -d); trap 'rm -rf -- "$W"' EXIT
FLAGS=(-std=c11 -Wall -Wextra -Werror -I"$MESA/include")
"$CC" "${FLAGS[@]}" -shared -fPIC "$HERE/test-provider.c" -o "$W/provider.so"
"$CC" "${FLAGS[@]}" -shared -fPIC -DOMIT_clWaitForEvents "$HERE/test-provider.c" -o "$W/incomplete.so"
"$CC" "${FLAGS[@]}" "$HERE/test-bridge.c" -ldl -pthread -o "$W/test"
for mode in provider incomplete missing self; do
    bridge="$W/bridge-$mode.so"
    path="$W/$mode.so"
    if [[ $mode == self ]]; then path=$bridge; fi
    "$CC" "${FLAGS[@]}" -shared -fPIC "-DTOF_LOADER_PATH=\"$path\"" "$HERE/mali-opencl.c" \
        -Wl,--no-undefined -Wl,--version-script="$HERE/exports.map" -Wl,-soname,libGLES_mali.so \
        -ldl -pthread -o "$bridge"
    expect=fail; if [[ $mode == provider ]]; then expect=ok; fi
    "$W/test" "$bridge" "$expect"
    printf 'PASS: %s\n' "$mode"
done
