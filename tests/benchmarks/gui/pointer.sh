#!/bin/sh
set -eu
binary=$(mktemp)
trap 'rm -f "$binary"' EXIT
cc -std=gnu11 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc \
  tests/benchmarks/gui/pointer.c src/ui/pointer.c src/ui/tree.c src/ui/dialog.c \
  src/ui/scene3d.c src/ui/scene3d_color.c src/ui/scene3d_geometry.c \
  src/ui/scene3d_layout.c src/ui/scene3d_math.c -lm -o "$binary"
"$binary"
