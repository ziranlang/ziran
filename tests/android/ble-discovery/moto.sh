#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
here=tests/android/ble-discovery
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
tools=$sdk/build-tools/35.0.0
api=$sdk/platforms/android-36/android.jar
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
export ZIRAN_ROOT=$PWD
ndk=$sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin
mkdir -p "$out/assets" "$out/lib/armeabi-v7a"
build/ziran-compile source "$here/Discovery.kt" -o "$out/assets/discovery.zx"
make -s -j1 -f "$here/Makefile" CC="$ndk/armv7a-linux-androideabi26-clang" \
    DISCOVERY=modules/host/ble-discovery/native.c OUT="$out/lib/armeabi-v7a/libprobe.so"
javac --release 11 -cp "$api" -d "$out" android/java/com/ziran/app/{ZxBleScan,MainThread,ZxRuntimeThread}.java \
    modules/private-storage/java/{PredecessorPreferences,PrivatePreferences,RecordingFiles}.java \
    modules/host/gatt/java/Gatt.java modules/host/ble-discovery/java/BleDiscovery.java \
    modules/host/location-settings/java/LocationSettings.java "$here/Probe.java"
"$tools/d8" --thread-count 1 --min-api 26 --lib "$api" --output "$out" \
    "$out"/com/ziran/app/*.class "$out"/com/ziran/modules/*.class "$out"/org/ziranlang/discovery/test/*.class
"$tools/aapt2" link -I "$api" --manifest "$here/AndroidManifest.xml" -o "$out/test.apk"
(cd "$out" && zip -q -0 test.apk classes.dex lib/armeabi-v7a/libprobe.so assets/discovery.zx)
"$tools/zipalign" 4 "$out/test.apk" "$out/aligned.apk"
export ANDROID_DEBUG_STORE_PASSWORD=android
"$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
    --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false --out "$out/probe.apk" "$out/aligned.apk"
"$tools/apksigner" verify "$out/probe.apk"
package=org.ziranlang.discovery.test
moto=(adb -s ZE2223BQZT)
exec 9>"$HOME/.cache/harmony/moto.lock"
flock -w 600 9
[[ $("${moto[@]}" get-serialno) == ZE2223BQZT ]]
installed=$("${moto[@]}" shell pm list packages "$package")
[[ -z $installed ]]
"${moto[@]}" install "$out/probe.apk"
trap 'rm -rf "$out"; "${moto[@]}" uninstall "$package" || exit 1' EXIT
timeout 60 "${moto[@]}" shell am instrument -w -r "$package/.Probe" | tee "$out/result"
grep -Fx 'INSTRUMENTATION_RESULT: discovery=PASS' "$out/result"
grep -Fx 'INSTRUMENTATION_CODE: -1' "$out/result"
