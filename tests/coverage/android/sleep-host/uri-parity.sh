#!/bin/sh
# From the SDK root, use --zx-only for a phone-free compiler regression.
# For --moto-only, pass the Gradle distribution's lib directory as argument 2.
set -eu
here=tests/coverage/android/sleep-host
work=$(mktemp -d "${TMPDIR:?}/sleep-uri.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
case ${1-} in
    --zx-only)
        export ZIRAN_ROOT="$PWD"
        build/ziran-compile source "$here/SleepUri.kt" -o "$work/uri.zx"
        spec/zx-spec/build/zx01-check "$work/uri.zx"
        build/ziran-run "$work/uri.zx" > "$work/out"
        ;;
    --moto-only)
        lib=${2:?Pass the Gradle lib directory}
        jar=$(cd tests/coverage/android && python3 -B -c '
from run import load_pin, resolve_jar, sha256_of
pin = load_pin()
jar = resolve_jar(pin)
if sha256_of(jar) != pin["sha256"]:
    raise SystemExit("Unexpected Android SDK digest")
print(jar.resolve())')
        sdk=$(dirname "$(dirname "$(dirname "$jar")")")
        set -- "$lib"/kotlin-stdlib-*.jar
        test "$#" = 1 && test -f "$1" || exit 2
        java -XX:ActiveProcessorCount=1 -Xmx256m -cp "$lib/*" \
            org.jetbrains.kotlin.cli.jvm.K2JVMCompiler -no-stdlib -no-reflect \
            -classpath "$jar:$1" -d "$work" "$here/SleepUri.kt"
        "$sdk/build-tools/37.0.0/d8" --min-api 28 --lib "$jar" --classpath "$1" \
            --output "$work" "$work/SleepUriKt.class"
        flock -w 600 "$HOME/.cache/harmony/moto.lock" sh -eu -c '
            moto() { adb -s ZE2223BQZT "$@"; }
            test "$(moto shell getprop ro.serialno)" = ZE2223BQZT
            test "$(moto shell getprop ro.build.version.sdk)" = 28
            remote=$(moto shell mktemp -d /data/local/tmp/ziran-uri.XXXXXX)
            case "$remote" in /data/local/tmp/ziran-uri.??????) ;; *) exit 1 ;; esac
            cleanup() { moto shell rm -rf "$remote"; }
            trap cleanup EXIT
            moto push "$1/classes.dex" "$remote/classes.dex" >&2
            moto shell CLASSPATH="$remote/classes.dex" app_process /system/bin SleepUriKt
        ' sh "$work" > "$work/out"
        ;;
    *) exit 2 ;;
esac
diff -u "$here/SleepUri.expected" "$work/out"
