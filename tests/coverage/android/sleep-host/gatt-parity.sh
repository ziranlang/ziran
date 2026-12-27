#!/bin/sh
# Run from the SDK root with built compiler, checker and runner.
set -eu
case ${1-} in ''|--moto-only) ;; *) exit 2 ;; esac
here=tests/coverage/android
jar=$(cd "$here" && python3 -B -c '
from run import load_pin, resolve_jar, sha256_of
pin = load_pin()
jar = resolve_jar(pin)
if sha256_of(jar) != pin["sha256"]:
    raise SystemExit("Unexpected Android SDK digest")
print(jar.resolve())')
work=$(mktemp -d "${TMPDIR:?}/sleep-gatt.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
source="$here/sleep-host/SleepGatt.java"
javac -J-XX:ActiveProcessorCount=1 --release 8 -cp "$jar" -d "$work" "$source"
sh "$here/ble-reference.sh" "$jar" "$work" "$work" SleepGatt > "$work/moto"
awk 'NR > 20 || $0 != "true" { print NR, $0; exit 1 } END { if (NR != 20) exit 1 }' "$work/moto"
echo 'Moto API 28 passed 20 GATT and scan configuration checks'
if [ "${1-}" = --moto-only ]; then exit 0; fi
export ZIRAN_ROOT="$PWD"
build/ziran-compile source "$source" -o "$work/gatt.zx"
spec/zx-spec/build/zx01-check "$work/gatt.zx"
build/ziran-run "$work/gatt.zx" > "$work/zx"
diff -u "$work/moto" "$work/zx"
