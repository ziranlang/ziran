#!/bin/sh
# Compile only the reference host from the pinned, prepared sources.
set -eu
here=$(dirname "$0")
work=$(realpath "${1:?supply the verified preparation directory}")
test ! -e "$work/clever-jit" || { echo 'Reference host already exists' >&2; exit 1; }
export CLVR="$work/compiler/bin/clever"
src=$work/upstream
out=$src/out/jit_x86_64
bash "$src/tools/build_jit_x86_64.sh" emit
# The upstream C build also needs the two generated API headers and libm.
"$CLVR" header "$src/src/api.clvr" -o "$out/cw_interp.h"
"$CLVR" header "$src/src/jit_x86_64_api.clvr" -o "$out/cw_jit_x86_64.h"
CC=clang-19 sh "$here/host.sh" "$work"
