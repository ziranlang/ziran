#!/bin/sh
# From the Ziran root. No APK, app data, window or display settings needed.
set -eu
ndk=${ANDROID_NDK_HOME:-$HOME/Android/Sdk/ndk/28.2.13676358}
cc=$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/armv7a-linux-androideabi28-clang
binary=$(mktemp "${TMPDIR:-/tmp}/ziran-grid.XXXXXXXX")
trap 'unlink "$binary"' EXIT
"$cc" -std=gnu11 -O2 -Wall -Wextra -Werror -Isrc tests/benchmarks/gui/android/grid.c \
  src/platform/gpu/renderer.c src/platform/gpu/scene.c src/platform/gpu/three_snapshot.c \
  src/ui/glide.c src/ui/masks.c src/ui/css/border.c src/ui/css/gradient.c \
  src/ui/css/background.c src/ui/css/numeric.c src/ui/css/syntax.c src/ui/css/color.c \
  src/ui/scene3d.c src/ui/scene3d_layout.c src/ui/scene3d_geometry.c \
  src/ui/scene3d_math.c src/ui/scene3d_color.c tests/windows/gpu_scene_host.c \
  -lEGL -lGLESv3 -lm -o "$binary"
exec 9>"$HOME/.cache/harmony/moto.lock"
flock -w 600 9
moto() { adb -s ZE2223BQZT "$@"; }
test "$(moto shell getprop ro.serialno | tr -d '\r')" = ZE2223BQZT
remote=/data/local/tmp/${binary##*/}
trap 'unlink "$binary"; moto shell rm "$remote"' EXIT
moto push "$binary" "$remote"
moto shell chmod 700 "$remote"
moto shell "$remote"
