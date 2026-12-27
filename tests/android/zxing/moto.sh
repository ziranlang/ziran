#!/bin/bash
# Run with ../../kryon/sleep as the argument, from a built SDK.
set -euo pipefail
cd "$(dirname "$0")/../../.."
here=tests/android/zxing
export ZIRAN_ROOT=$PWD
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
tools=$sdk/build-tools/35.0.0
api=$sdk/platforms/android-36/android.jar
ndk=$sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/assets" "$out/lib/armeabi-v7a"
jar=$(sh android/zxing.sh "$out")
python3 -B "$here/generate.py" "$1" "$jar" > "$out/Scan.kt"
build/ziran-compile source "$out/Scan.kt" -o "$out/assets/app.zx"
make -s -j1 -f "$here/Makefile" CC="$ndk/armv7a-linux-androideabi26-clang" \
    BARCODE=modules/host/barcode/native.c \
    CRYPTO="$(python3 -B tools/runner/sources.py android modules/crypto/native.json)" \
    OUT="$out/lib/armeabi-v7a/libprobe.so"
javac --release 11 -cp "$api:$jar" -d "$out" android/optional/zxing/com/ziran/app/ZxBarcode.java \
    modules/host/barcode/java/Barcode.java "$here/Probe.java"
"$tools/d8" --thread-count 1 --min-api 26 --lib "$api" --output "$out" "$jar" \
    "$out"/com/ziran/app/*.class "$out"/com/ziran/modules/*.class "$out"/org/ziranlang/barcode/test/*.class
"$tools/aapt2" link -I "$api" --manifest "$here/AndroidManifest.xml" -o "$out/probe.apk"
(cd "$out" && zip -q -0 probe.apk classes.dex lib/armeabi-v7a/libprobe.so assets/app.zx)
"$tools/zipalign" 4 "$out/probe.apk" "$out/aligned.apk"
export ANDROID_DEBUG_STORE_PASSWORD=android
"$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
    --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false --out "$out/signed.apk" "$out/aligned.apk"
"$tools/apksigner" verify "$out/signed.apk"
unzip -p "$out/signed.apk" assets/app.zx | cmp - "$out/assets/app.zx"
package=org.ziranlang.barcode.test
moto=(adb -s ZE2223BQZT)
exec 9>"$HOME/.cache/harmony/moto.lock"
flock -w 600 9
[[ $("${moto[@]}" get-serialno) == ZE2223BQZT ]]
installed=$("${moto[@]}" shell pm list packages "$package")
[[ -z $installed ]]
"${moto[@]}" install "$out/signed.apk"
trap 'rm -rf "$out"; "${moto[@]}" uninstall "$package" || exit 1' EXIT
timeout 180 "${moto[@]}" shell am instrument -w -r "$package/.Probe" | tee "$out/result"
grep -Fx 'INSTRUMENTATION_RESULT: scan=100' "$out/result"
grep -Fx 'INSTRUMENTATION_CODE: -1' "$out/result"
