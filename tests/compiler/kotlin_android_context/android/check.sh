#!/bin/bash
# --build-only makes and verifies the APK without invoking adb.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
run=true
if [[ ${1:-} == --build-only ]]; then
    run=false
    shift
fi
if (( $# > 1 )) || { $run && (( $# != 1 )); }; then
    echo "usage: $0 [--build-only] IMAGE.zx" >&2
    exit 2
fi
image=
if (( $# )); then
    image=$(realpath -e "$1")
    [[ -f $image && -s $image ]]
fi
cd "$here/../../../.."
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
tools=$sdk/build-tools/35.0.0
platform=$sdk/platforms/android-36/android.jar
ndk=$sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin
tmp=$(mktemp -d "${TMPDIR:-/tmp}/kotlin-context.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
lib=$tmp/lib/armeabi-v7a
mkdir -p "$lib" "$tmp/assets"
make -s -f "$here/Makefile" CC="$ndk/armv7a-linux-androideabi24-clang" OUT="$lib"
javac -J-XX:ActiveProcessorCount=1 -J-Xmx128m --release 11 -encoding UTF-8 \
    -classpath "$platform" -d "$tmp" android/java/com/ziran/app/*.java modules/private-storage/java/{PredecessorPreferences,PrivatePreferences,RecordingFiles}.java modules/host/broadcasts/java/Broadcasts.java modules/host/gatt/java/Gatt.java modules/host/pcm/java/Pcm.java \
    modules/host/activity-results/java/ActivityResults.java "$here/InsetsProbe.java" "$here/Launch.java" "$here/Probe.java"
"$tools/d8" --thread-count 1 --min-api 24 --lib "$platform" --output "$tmp" \
    "$tmp"/probe/*.class "$tmp"/com/ziran/app/*.class "$tmp"/com/ziran/modules/*.class "$tmp"/org/ziranlang/kotlincontext/test/*.class
"$tools/aapt2" link -I "$platform" --manifest "$here/AndroidManifest.xml" -o "$tmp/probe.apk"
if [[ -n $image ]]; then
    ZIRAN_ROOT=$PWD "${ZIRAN_COMPILER:-build/ziran-compile}" source "$here/launch.ts" -o "$tmp/assets/activity.zx"
    spec/zx-spec/build/zx01-check "$tmp/assets/activity.zx"
fi
cd "$tmp"
zip -q -0 probe.apk classes.dex lib/armeabi-v7a/libprobe.so
if [[ -n $image ]]; then
    ln -s "$image" assets/app.zx
    zip -q -0 probe.apk assets/app.zx assets/activity.zx
fi
"$tools/zipalign" 4 probe.apk aligned.apk
export ANDROID_DEBUG_STORE_PASSWORD=android
"$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
    --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false --out signed.apk aligned.apk
"$tools/apksigner" verify signed.apk
"$tools/zipalign" -c 4 signed.apk
if [[ -n $image ]]; then
    unzip -p signed.apk assets/app.zx | cmp - "$image"
fi
echo 'PASS ARMv7 instrumentation APK build and signature'
$run || exit 0

package=org.ziranlang.kotlincontext.test
moto=(adb -s ZE2223BQZT)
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
trap 'cd "$here"; rm -rf "$tmp"; "${moto[@]}" uninstall "$package" || exit 1' EXIT
timeout 90 "${moto[@]}" shell am instrument -w -r "$package/.Probe" | tee result
grep -Fx 'INSTRUMENTATION_RESULT: preferences=PASS' result
grep -Fx 'INSTRUMENTATION_RESULT: broadcasts=PASS' result
grep -Fx 'INSTRUMENTATION_RESULT: recordings=PASS' result
grep -Fx 'INSTRUMENTATION_RESULT: bluetooth=PASS' result
grep -Fx 'INSTRUMENTATION_RESULT: dispatch=PASS' result
grep -Fx 'INSTRUMENTATION_RESULT: audio=PASS' result
grep -Fx 'INSTRUMENTATION_RESULT: activity=PASS' result
grep -Fx 'INSTRUMENTATION_RESULT: bars=PASS' result
grep -Fx 'INSTRUMENTATION_RESULT: shortcuts=PASS' result
grep -Fx 'INSTRUMENTATION_CODE: -1' result
