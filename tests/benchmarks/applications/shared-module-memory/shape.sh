#!/bin/sh
set -eu
cd "$(dirname "$0")/../../../.."
d=tests/benchmarks/applications/shared-module-memory
binary=$(mktemp "$TMPDIR/zx-shape.XXXXXXXX")
trap 'unlink "$binary"' EXIT
cc -std=c11 -O2 -D_GNU_SOURCE -DZX_SHAPE_PROBE -DZX_PORTABLE "$@" \
  -Izx-runtime/src -Izx-runtime/.deps/spec/src "$d/overlap.c" \
  zx-runtime/src/zx/context.c zx-runtime/build/libzx.a -lm -o "$binary"
for app in workbook calculator; do
  for mode in init all; do
    echo "Workbook / Werkzeug $app $mode"
    "$binary" ../../kryon/workbook/build/workbook.zx "../../waozi/werkzeug/build/$app.zx.bin" "$mode" "$mode"
  done
done
