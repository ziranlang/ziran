#!/bin/bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
tools=$sdk/build-tools/35.0.0
platform=$sdk/platforms/android-35/android.jar
package=org.ziranlang.pendingalarms.test
instrument_args=()
if (( $# == 1 )) && [[ $1 == --kotlin ]]; then
    instrument_args=(-e kotlin true)
elif (( $# )); then
    echo "Usage: $0 [--kotlin]" >&2
    exit 2
fi
moto=(adb -s ZE2223BQZT)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/pending-alarms.XXXXXXXX")
installed=false
cleanup() {
    cd "$here"
    rm -rf "$tmp"
    if $installed; then
        "${moto[@]}" uninstall "$package" || exit 1
        packages=$("${moto[@]}" shell pm list packages "$package") || exit 1
        [[ -z $packages ]] || exit 1
        echo 'PASS probe removed'
    fi
}
trap cleanup EXIT
cd "$tmp"
classpath=$platform
runtime=()
d8=$tools/d8
if (( ${#instrument_args[@]} )); then
    # Build Tools 35 cannot rewrite Kotlin 2.2 metadata.
    d8=$sdk/build-tools/37.0.0/d8
    kotlin_home=${KOTLIN_HOME:-/opt/android-studio-for-platform/plugins/Kotlin/kotlinc}
    stdlib=$kotlin_home/lib/kotlin-stdlib.jar
    # Let Kotlin resolve Probe first, then compile Probe against the Kotlin classes.
    bash "$kotlin_home/bin/kotlinc" -J-XX:ActiveProcessorCount=1 -jvm-target 11 \
        -classpath "$platform" -d . "$here"/kotlin/*.kt "$here/Probe.java"
    classpath="$platform:.:$stdlib"
    runtime=("$stdlib")
fi
javac -J-XX:ActiveProcessorCount=1 -J-Xmx128m --release 11 -classpath "$classpath" -d . "$here/Probe.java"
"$d8" --thread-count 1 --min-api 24 --lib "$platform" --output . org/ziranlang/pendingalarms/test/*.class "${runtime[@]}"
"$tools/aapt2" link -I "$platform" --manifest "$here/AndroidManifest.xml" -o probe.apk
zip -q -0 probe.apk classes.dex
"$tools/zipalign" 4 probe.apk aligned.apk
export ANDROID_DEBUG_STORE_PASSWORD=android
"$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
    --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false --out signed.apk aligned.apk
"$tools/apksigner" verify signed.apk
"$tools/zipalign" -c 4 signed.apk
echo 'PASS instrumentation APK build and signature'

exec 9>"$HOME/.cache/harmony/moto.lock"
flock -w 600 9
[[ $("${moto[@]}" get-serialno) == ZE2223BQZT ]]
[[ $("${moto[@]}" get-state) == device ]]
packages=$("${moto[@]}" shell pm list packages "$package")
if [[ -n $packages ]]; then
    echo "Refusing to replace an existing $package installation" >&2
    exit 1
fi
"${moto[@]}" install signed.apk
installed=true
timeout 90 "${moto[@]}" shell am instrument -w -r "${instrument_args[@]}" "$package/.Probe" | tee result
grep -Fqx 'INSTRUMENTATION_RESULT: pendingAlarms=PASS' result
grep -Fqx 'INSTRUMENTATION_RESULT: alarmClockShow=PASS' result
grep -Fqx 'INSTRUMENTATION_RESULT: alarmClockCancel=PASS' result
grep -Fqx 'INSTRUMENTATION_RESULT: alarmClockRestored=PASS' result
grep -Fqx 'INSTRUMENTATION_RESULT: callbacks=2' result
if (( ${#instrument_args[@]} )); then
    grep -Fqx 'INSTRUMENTATION_RESULT: kotlin=PASS' result
    grep -Fqx 'INSTRUMENTATION_RESULT: directChecks=2' result
fi
grep -Fqx 'INSTRUMENTATION_CODE: -1' result
