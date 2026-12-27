#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
export ZIRAN_ROOT=$PWD ZIRAN_DISTRIBUTION=direct ZIRAN_WALT_PAY=0
unset ZIRAN_ANDROID_ROOM_SCHEMAS ZIRAN_ANDROID_KOTLIN_SOURCES
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
src="$work/source set"
mkdir -p "$src/nested"
entry=$src/Main.kt
image=$work/app.zx
compile() { python3 -B android/kotlin.py "$entry" -o "$image"; }
printf '%s\n' 'fun main() { println(42) }' > "$entry"
compile
spec/zx-spec/build/zx01-check "$image"
printf '%s\n' 'fun main() { println(answer()) }' > "$entry"
printf '%s\n' 'fun answer() = 42' > "$src/nested/Values.kt"
export ZIRAN_ANDROID_KOTLIN_SOURCES=$src
compile
spec/zx-spec/build/zx01-check "$image"
python3 tools/check-distribution.py "$image" direct 0
"${BUILD_DIR:-build}/ziran-compile" services "$image" --sdk-from "$entry" --target android -o "$work"
rm "$image"
reject() {
    if compile > "$work/log" 2>&1; then echo 'unexpected Kotlin build success' >&2; exit 1; fi
    test ! -e "$image"
    grep -F "$1" "$work/log" >/dev/null || { head -c 500 "$work/log" >&2; exit 1; }
}
ZIRAN_ANDROID_KOTLIN_SOURCES="$src/nested" reject 'outside the Kotlin source set'
ZIRAN_ANDROID_ROOM_SCHEMAS="$work/missing" reject 'invalid Room schema directory'
printf '%s\n' 'fun answer( =' > "$src/nested/Values.kt"
reject 'Values.kt'
