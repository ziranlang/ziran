#!/bin/sh
# Run compiled Java against the Moto's framework. Only the dex run holds the phone.
set -eu
jar=$1
classes=$2
entry=${4-BleConfiguration}
case "$entry" in BleConfiguration|SleepGatt) ;; *) exit 2 ;; esac
out=$3
sdk=$(dirname "$(dirname "$(dirname "$jar")")")
"$sdk/build-tools/37.0.0/d8" --min-api 28 --lib "$jar" --output "$out" "$classes/$entry.class"
flock -w 600 "$HOME/.cache/harmony/moto.lock" sh -eu -c '
    moto() { adb -s ZE2223BQZT "$@"; }
    test "$(moto shell getprop ro.build.version.sdk)" = 28
    remote=$(moto shell mktemp -d /data/local/tmp/ziran-ble.XXXXXX)
    case "$remote" in /data/local/tmp/ziran-ble.??????) ;; *) exit 1 ;; esac
    cleanup() {
        moto shell rm -rf "$remote"
    }
    trap cleanup EXIT
    moto push "$1/classes.dex" "$remote/classes.dex" >&2
    moto shell CLASSPATH="$remote/classes.dex" app_process /system/bin "$2"
' sh "$out" "$entry"
