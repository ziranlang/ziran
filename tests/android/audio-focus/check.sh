#!/bin/bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
tools=$sdk/build-tools/35.0.0
platform=$sdk/platforms/android-35/android.jar
package=org.ziranlang.audiofocus.test
moto=(adb -s ZE2223BQZT)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/audio-focus.XXXXXXXX")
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
export _JAVA_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx128m -XX:+UseSerialGC'
javac --release 11 -classpath "$platform" -d . "$here/Probe.java" \
    "$here/../../../android/java/com/ziran/app/ZxAudioFocus.java"
"$tools/d8" --thread-count 1 --min-api 26 --lib "$platform" --output . \
    org/ziranlang/audiofocus/test/*.class com/ziran/app/*.class
"$tools/aapt2" link -I "$platform" --manifest "$here/AndroidManifest.xml" -o probe.apk
zip -q -0 probe.apk classes.dex
"$tools/zipalign" 4 probe.apk aligned.apk
export ANDROID_DEBUG_STORE_PASSWORD=android
"$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
    --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false --out signed.apk aligned.apk
"$tools/apksigner" verify signed.apk
exec 9>"$HOME/.cache/harmony/moto.lock"
flock -w 600 9
[[ $("${moto[@]}" get-state) == device ]]
packages=$("${moto[@]}" shell pm list packages "$package")
[[ -z $packages ]]
"${moto[@]}" install signed.apk
installed=true
check_idle() {
    "${moto[@]}" shell dumpsys audio | awk '
        /Audio Focus stack entries/ { stack=1; next }
        stack && /No external focus policy/ { stack=0; seen=1; next }
        stack && NF { busy=1 }
        /In ring or call: false/ { idle=1 }
        END { exit !(seen && idle && !busy && !stack) }
    ' || { echo 'Cannot confirm idle audio focus and phone state' >&2; exit 1; }
}
check_idle
timeout 60 "${moto[@]}" shell am instrument -w -r "$package/.Probe" | tee result
grep -Fqx 'INSTRUMENTATION_RESULT: audioFocus=PASS' result
grep -Fqx 'INSTRUMENTATION_CODE: -1' result
check_idle
echo 'PASS empty focus stack before and after instrumentation'
