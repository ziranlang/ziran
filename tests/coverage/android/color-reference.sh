#!/bin/sh
# Use the attached API 28 framework for execution. The SDK jar is compile-only.
set -eu
jar=$1
out=$2
sdk=$(dirname "$(dirname "$(dirname "$jar")")")
javac -Xlint:-options --release 8 -cp "$jar" -d "$out" "$(dirname "$0")/PackedColor.java"
"$sdk/build-tools/37.0.0/d8" --min-api 28 --lib "$jar" --output "$out" "$out/PackedColor.class"
flock -w 600 "$HOME/.cache/harmony/moto.lock" sh -eu -c '
    moto() { adb -s ZE2223BQZT "$@"; }
    test "$(moto shell getprop ro.build.version.sdk)" = 28
    remote=$(moto shell mktemp -d /data/local/tmp/ziran-color.XXXXXX)
    case "$remote" in /data/local/tmp/ziran-color.??????) ;; *) exit 1 ;; esac
    cleanup() {
        moto shell rm -rf "$remote"
    }
    trap cleanup EXIT
    moto push "$1/classes.dex" "$remote/classes.dex" >&2
    moto shell CLASSPATH="$remote/classes.dex" app_process /system/bin PackedColor
' sh "$out"
