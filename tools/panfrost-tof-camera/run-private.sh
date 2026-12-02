#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Run on Android in a shell with bash and timeout; private bundle only.
set -euo pipefail
DIR=${1:?Absolute private bundle directory}
TYPE=${2:?gpu or cpu}
INDEX=${3:?Platform index}
OPTIONS=${4:-}
[[ $DIR =~ ^/data/local/tmp/[A-Za-z0-9_-][A-Za-z0-9_.-]*$ && ! -L $DIR ]]
[[ $TYPE == gpu || $TYPE == cpu ]]
[[ $INDEX =~ ^[0-9]{1,3}$ ]]
[[ ${TOF_PRIVATE_ICD_CONFIRMED:-} == yes ]] || { echo 'Confirm your loader supports OCL_ICD_FILENAMES and OCL_ICD_VENDORS before running'; exit 2; }
cd "$DIR"
sha256sum -c SHA256SUMS.txt
mapfile -t target < target.txt
[[ ${#target[@]} == 2 && ${target[1]} == "$DIR" && $(getprop ro.product.device) == "${target[0]}" ]] || { echo "Wrong target device or directory"; exit 1; }
[[ -d empty-icd && ! -L empty-icd && -z $(ls -A empty-icd) ]]
export LD_LIBRARY_PATH="$DIR/lib"
export OCL_ICD_FILENAMES="$DIR/lib/libRusticlOpenCL.so.1"
export OCL_ICD_VENDORS="$DIR/empty-icd"
unset RUSTICL_DEVICE_TYPE
if [[ $TYPE == cpu ]]; then export RUSTICL_ENABLE=llvmpipe; else export RUSTICL_ENABLE=panfrost; fi
# Never retry in a different mode or rewrite proprietary caches.
timeout 120 "$DIR/compute-probe" "$DIR/bridge/libGLES_mali.so" "$TYPE" "$INDEX"
count=0
while IFS=$'\t' read -r -a fields; do
    [[ ${#fields[@]} -ge 2 && ${fields[0]} =~ ^[0-9][0-9]\.cl$ ]]
    timeout 180 "$DIR/cache-probe" "$DIR/bridge/libGLES_mali.so" "$TYPE" "$INDEX" "$DIR/sources/${fields[0]}" "$OPTIONS" "${fields[@]:1}"
    count=$((count+1))
done < "$DIR/sources/kernels.tsv"
(( count > 0 ))
echo "PASS: $TYPE compute and $count source/cache blocks; NOT a camera or depth accuracy pass"
