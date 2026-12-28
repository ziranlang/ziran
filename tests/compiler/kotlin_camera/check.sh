#!/bin/bash
# Run at the SDK root after building ziran-compile and libzx.
set -eu
export ZIRAN_ROOT=$PWD
testdir=tests/compiler/kotlin_camera
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
build/ziran-compile source "$testdir/run.ts" -o "$out/camera.zx"
cc -std=gnu11 -Isrc -Imodules/host -Wl,--export-dynamic -o "$out/run" \
  "$testdir/register.c" tests/zx-image/run-native.c modules/host/services.c \
  modules/host/activity-lifecycle/native.c modules/json/host.c src/zx/context.c src/zx/apps.c \
  -Wl,--whole-archive build/libzx.a -Wl,--no-whole-archive -l:libcurl.so.4 -lm -ldl -lpthread
"$out/run" "$out/camera.zx"
