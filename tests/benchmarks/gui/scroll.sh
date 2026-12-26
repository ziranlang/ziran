#!/bin/sh
set -eu
binary=$(mktemp)
trap 'rm -f "$binary"' EXIT
cc -std=gnu11 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc \
  tests/benchmarks/gui/scroll.c src/ui/layout/scene.c src/ui/layout/scroll.c \
  src/ui/css/border.c -lm -o "$binary"
"$binary"
