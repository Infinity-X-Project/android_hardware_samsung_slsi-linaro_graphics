#!/usr/bin/env bash
set -euo pipefail
PROBE=${1:?Probe executable}; BRIDGE=${2:?Absolute bridge path}; TYPE=${3:?gpu or cpu}; PLATFORM=${4:?Platform index}; SOURCES=${5:?Extracted directory}; OPTIONS=${6:-}
count=0
while IFS=$'\t' read -r -a fields; do
    [[ ${#fields[@]} -ge 2 && ${fields[0]} =~ ^[0-9][0-9]\.cl$ ]]
    printf 'Testing %s\n' "${fields[0]}"
    "$PROBE" "$BRIDGE" "$TYPE" "$PLATFORM" "$SOURCES/${fields[0]}" "$OPTIONS" "${fields[@]:1}"
    count=$((count+1))
done < "$SOURCES/kernels.tsv"
(( count > 0 ))
echo "PASS: $count source/cache blocks (not camera execution)"
