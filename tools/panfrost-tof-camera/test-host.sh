#!/usr/bin/env bash
set -euo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
MESA=${1:?Mesa source}; CC=${CC:-cc}
W=$(mktemp -d); trap 'rm -rf -- "$W"' EXIT
"$CC" -std=c11 -Wall -Wextra -Werror -I"$MESA/include" "$HERE/compute-probe.c" -ldl -o "$W/probe"
"$CC" -std=c11 -Wall -Wextra -Werror -shared -fPIC -I"$MESA/include" "$HERE/../panfrost-tof-cache/test-provider.c" -o "$W/provider.so"
expect() {
    local expected=$1; shift; local rc=0
    "$@" || rc=$?
    [[ $rc == "$expected" ]]
}
expect 1 "$W/probe" "$W/missing.so" cpu 0
expect 2 "$W/probe" "$W/provider.so" gpu -1
expect 2 "$W/probe" "$W/provider.so" auto 0
expect 1 "$W/probe" "$W/provider.so" gpu 1
# Old cache fixture does not report a real device type; reject rather than claim compute success.
expect 1 "$W/probe" "$W/provider.so" cpu 0
expect 1 "$W/probe" "$W/provider.so" gpu 0
echo 'PASS: input and unavailable/unqualified device rejection; no real compute tested'
