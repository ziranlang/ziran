#!/bin/sh
set -eu
cd "$(dirname "$0")/../../../.."
cc -std=c11 "${2:--O2}" -D_DEFAULT_SOURCE -DZX_PORTABLE -Izx-runtime/src -Izx-runtime/.deps/spec/src \
  tests/benchmarks/applications/shared-module-memory/overlap.c zx-runtime/src/zx/context.c \
  zx-runtime/build/libzx.a -lm -o "$1"
