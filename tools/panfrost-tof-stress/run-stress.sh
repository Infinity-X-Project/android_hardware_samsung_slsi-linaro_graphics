#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
DIR=${1:?Batch 5 private bundle path}; TYPE=${2:?gpu or cpu}; INDEX=${3:?Platform index}
CYCLES=${4:-10}; ITER=${5:-100}; ELEMENTS=${6:-65536}
[[ $HERE =~ ^/data/local/tmp/[A-Za-z0-9_-][A-Za-z0-9_.-]*$ ]]
[[ $DIR =~ ^/data/local/tmp/[A-Za-z0-9_-][A-Za-z0-9_.-]*$ && ! -L $DIR && $DIR != "$HERE" ]]
[[ $TYPE == gpu || $TYPE == cpu ]]
[[ ${TOF_PRIVATE_ICD_CONFIRMED:-} == yes ]] || { echo 'Confirm loader isolation first'; exit 2; }
if [[ $TYPE == gpu ]]; then
    [[ ${TOF_PANFROST_OWNER_CONFIRMED:-} == yes ]] || { echo 'Confirm Panfrost sole G3D ownership first'; exit 2; }
    [[ ! -e /dev/mali0 ]] || { echo 'Mali node still present; stop'; exit 1; }
fi
(cd "$HERE"; sha256sum -c SHA256SUMS.txt)
cd "$DIR"
sha256sum -c SHA256SUMS.txt
mapfile -t target < target.txt
[[ ${#target[@]} == 2 && ${target[1]} == "$DIR" && $(getprop ro.product.device) == "${target[0]}" ]]
[[ -d empty-icd && ! -L empty-icd && -z $(ls -A empty-icd) ]]
export LD_LIBRARY_PATH="$DIR/lib"
export OCL_ICD_FILENAMES="$DIR/lib/libRusticlOpenCL.so.1"
export OCL_ICD_VENDORS="$DIR/empty-icd"
unset RUSTICL_DEVICE_TYPE
if [[ $TYPE == cpu ]]; then export RUSTICL_ENABLE=llvmpipe; else export RUSTICL_ENABLE=panfrost; fi
# Require timeout with kill-after support; never launch an unbounded test.
command -v timeout >/dev/null
timeout -k 5 900 "$HERE/stress" "$DIR/bridge/libGLES_mali.so" "$TYPE" "$INDEX" "$CYCLES" "$ITER" "$ELEMENTS"
echo 'Stress completed. Inspect device identity and logs; no ToF production approval.'
