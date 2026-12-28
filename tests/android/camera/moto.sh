#!/bin/bash
# Run immediately after build.sh against the same Gradle output.
set -euo pipefail
cd "$(dirname "$0")/../../.."
here=tests/android/camera
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
tools=$sdk/build-tools/35.0.0
api=$sdk/platforms/android-36/android.jar
classes=build/android/gplay/build/intermediates/javac/debug/compileDebugJavaWithJavac/classes
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
javac --release 11 -cp "$api:$classes" -d "$out" "$here/Probe.java"
"$tools/d8" --thread-count 1 --min-api 26 --lib "$api" --classpath "$classes" --output "$out" \
    "$out"/org/ziranlang/camerazx/probe/*.class
"$tools/aapt2" link -I "$api" --manifest "$here/Probe.xml" -o "$out/test.apk"
(cd "$out" && zip -q -0 test.apk classes.dex)
"$tools/zipalign" 4 "$out/test.apk" "$out/aligned.apk"
export ANDROID_DEBUG_STORE_PASSWORD=android
# Gradle keeps its debug key under ~/.config when that folder exists. Android lets
# the probe instrument the app only when one key signed both.
signer=$("$tools/apksigner" verify --print-certs build/camera-fixture.apk | sed -n 's/.*SHA-256 digest: //p' | head -1)
key=
for store in "$HOME/.config/.android/debug.keystore" "$HOME/.android/debug.keystore"; do
    [[ -f $store ]] || continue
    digest=$(keytool -exportcert -keystore "$store" -storepass android -alias androiddebugkey 2>/dev/null | sha256sum)
    if [[ ${digest%% *} == "$signer" ]]; then key=$store; fi
done
[[ -n $key ]] || { echo "No local debug key signed build/camera-fixture.apk" >&2; exit 1; }
"$tools/apksigner" sign --ks "$key" --ks-key-alias androiddebugkey \
    --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false --out "$out/probe.apk" "$out/aligned.apk"
"$tools/apksigner" verify "$out/probe.apk"
app=org.ziranlang.camerazx.test
probe=org.ziranlang.camerazx.probe
moto=(adb -s ZE2223BQZT)
exec 9>"$HOME/.cache/harmony/moto.lock"
flock -w 600 9
[[ $("${moto[@]}" get-serialno) == ZE2223BQZT ]]
[[ -z $("${moto[@]}" shell pm list packages org.ziranlang.camerazx) ]]
# A dark or locked screen never shows a camera view.
"${moto[@]}" shell dumpsys power | grep -m1 mWakefulness=
awake=$("${moto[@]}" shell settings get global stay_on_while_plugged_in | tr -d '\r')
trap 'rm -rf "$out"; "${moto[@]}" shell settings put global stay_on_while_plugged_in "$awake"' EXIT
"${moto[@]}" shell svc power stayon true
"${moto[@]}" shell input keyevent WAKEUP
"${moto[@]}" shell wm dismiss-keyguard
"${moto[@]}" install -t build/camera-fixture.apk
trap 'rm -rf "$out"; "${moto[@]}" shell settings put global stay_on_while_plugged_in "$awake"; "${moto[@]}" uninstall "$app"' EXIT
"${moto[@]}" install -t "$out/probe.apk"
trap 'rm -rf "$out"; "${moto[@]}" shell settings put global stay_on_while_plugged_in "$awake"; "${moto[@]}" uninstall "$probe"; "${moto[@]}" uninstall "$app"' EXIT
for mode in Denied NFC QR Barcode Smile; do
    if [[ $mode == QR ]]; then "${moto[@]}" shell pm grant "$app" android.permission.CAMERA; fi
    timeout 60 "${moto[@]}" shell am instrument -w -r -e mode "$mode" "$probe/.Probe" | tee "$out/result"
    grep -Fxq "INSTRUMENTATION_RESULT: camera=$mode PASS" "$out/result"
    grep -Fxq 'INSTRUMENTATION_CODE: -1' "$out/result"
done
