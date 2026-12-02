#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail
HERE=$(cd -- "$(dirname -- "$0")" && pwd)
MESA=${1:?Mesa source}; CC=${2:?Android ARM64 clang}; OUT=${3:?Fresh output directory}
TARGET=$("$CC" -dumpmachine)
[[ $TARGET == aarch64*android* ]] || { echo 'Expected Android ARM64 compiler' >&2; exit 1; }
[[ ! -e "$OUT" && ! -L "$OUT" ]]
mkdir "$OUT"
"$CC" -std=c11 -O2 -Wall -Wextra -Werror -I"$MESA/include" "$HERE/stress.c" -ldl -o "$OUT/stress"
cp "$HERE/run-stress.sh" "$OUT/"
(cd "$OUT"; sha256sum stress run-stress.sh > SHA256SUMS.txt)
echo 'Built standalone stress probe; not hardware tested.'
