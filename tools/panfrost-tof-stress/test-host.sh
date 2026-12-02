#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
MESA=${1:?Mesa source}; CC=${CC:-cc}
W=$(mktemp -d); trap 'rm -rf -- "$W"' EXIT
"$CC" -std=c11 -Wall -Wextra -Werror -I"$MESA/include" "$HERE/stress.c" -ldl -o "$W/stress"
"$CC" -std=c11 -Wall -Wextra -Werror -shared -fPIC -I"$MESA/include" "$HERE/../panfrost-tof-cache/test-provider.c" -o "$W/provider.so"
expect() { local wanted=$1; shift; local got=0; "$@" || got=$?; [[ $got == "$wanted" ]]; }
expect 1 "$W/stress" "$W/missing.so" cpu 0 1 1 4
expect 2 "$W/stress" "$W/provider.so" auto 0 1 1 4
expect 2 "$W/stress" "$W/provider.so" gpu -1 1 1 4
expect 2 "$W/stress" "$W/provider.so" gpu 0 101 1 4
expect 2 "$W/stress" "$W/provider.so" gpu 0 100 1000 4
expect 2 "$W/stress" "$W/provider.so" gpu 0 1 1 1048577
expect 1 "$W/stress" "$W/provider.so" cpu 0 1 1 4
expect 1 "$W/stress" "$W/provider.so" gpu 0 1 1 4
echo 'PASS: input bounds, missing provider and unqualified device rejection; no compute executed.'
