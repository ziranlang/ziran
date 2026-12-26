#!/bin/sh
# Native C99 calendar arithmetic only. No APK or clock changes.
set -eu
cd "$(dirname "$0")/../../.."
ndk=${ANDROID_HOME:-$HOME/Android/Sdk}/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin
probe=$(mktemp "$TMPDIR/dates.XXXXXXXX")
trap 'rm -f "$probe"' EXIT
"$ndk/armv7a-linux-androideabi21-clang" -std=c99 -O2 tests/coverage/dates/android.c -lm -o "$probe"
(
  flock -w 600 9
  phone() { adb -s ZE2223BQZT "$@"; }
  test "$(phone get-serialno)" = ZE2223BQZT
  remote=/data/local/tmp/ziran-${probe##*/}
  trap 'phone shell rm -f "$remote"' EXIT
  phone push "$probe" "$remote"
  phone shell chmod 700 "$remote"
  phone shell -T "$remote"
) 9>>"$HOME/.cache/harmony/moto.lock"
