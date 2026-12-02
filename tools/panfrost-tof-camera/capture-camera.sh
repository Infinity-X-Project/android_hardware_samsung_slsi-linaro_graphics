#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Read-only diagnostics from build host; user performs camera operations manually.
set -euo pipefail
OUT=${1:?New output directory}; SERIAL=${2:?ADB serial}; PHASE=${3:?baseline or candidate}
[[ $PHASE == baseline || $PHASE == candidate ]]
ADB=(adb -s "$SERIAL")
[[ $("${ADB[@]}" get-state) == device ]]
mkdir "$OUT"
for prop in ro.product.device ro.build.fingerprint ro.hardware.egl ro.hardware.vulkan; do
    printf '%s=' "$prop"; "${ADB[@]}" shell getprop "$prop"; done > "$OUT/device.txt"
printf '%s\n' "$PHASE" > "$OUT/phase.txt"
"${ADB[@]}" shell uname -a > "$OUT/kernel.txt"
"${ADB[@]}" shell dumpsys media.camera > "$OUT/camera.txt"
"${ADB[@]}" shell 'ls -l /dev/dri /dev/mali0 2>&1 || true' > "$OUT/gpu-nodes.txt"
"${ADB[@]}" logcat -d -t 2000 -v threadtime -s CameraService CameraProvider Camera3-Device ExynosCamera linker libc > "$OUT/camera-log.txt"
echo 'Captured read-only diagnostics; review for private information before sharing.'
