#!/bin/sh
set -eu
work=$1
src=$work/upstream
out=$src/out/jit_x86_64
"${CC:-clang-19}" -std=c11 -O3 -march=native -Wall -Wextra -Werror \
  -I"$src/jit" -I"$out" "$(dirname "$0")/host.c" \
  "$src/jit/jit_host_x86_64.c" "$src/jit/jit_cache_x86_64.c" \
  "$out/cw_jit_x86_64.c" "$out/cw_interp.c" -lm -o "$work/clever-jit"
