#!/bin/bash
# Build the camera-preview instrumentation probe and run it on the Moto e6 play.
set -euo pipefail
cd "$(dirname "$0")/../../.."
here=tests/android/camera-preview
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
tools=$sdk/build-tools/35.0.0
api=$sdk/platforms/android-36/android.jar
package=org.ziranlang.camerapreview.test
moto=(adb -s ZE2223BQZT)
out=$(mktemp -d "${TMPDIR:-/tmp}/camerapreview.XXXXXXXX")
trap 'rm -rf "$out"' EXIT
mkdir -p "$out/gen" "$out/classes"
export _JAVA_OPTIONS='-Xmx1200m -XX:ActiveProcessorCount=2'
python3 -B "$here/resolve.py" "$out/deps" "$PWD"
zxing=$(sh android/zxing.sh "$out/deps/cache")
classpath="$api:$(ls "$out/deps/jars"/*.jar | tr '\n' ':')$zxing"
"$tools/aapt2" compile --dir "$out/deps/res" -o "$out/res.zip"
"$tools/aapt2" link -I "$api" --manifest "$out/deps/manifest.xml" \
    -A "$out/deps/assets" --java "$out/gen" -o "$out/base.apk" "$out/res.zip"
app=org.ziranlang.camerapreview.test
app_r="$out/gen/$(echo "$app" | tr . /)/R.java"
while read -r library; do
    [[ -z $library ]] && continue
    target="$out/gen/$(echo "$library" | tr . /)"
    mkdir -p "$target"
    sed "s/^package .*/package $library;/" "$app_r" > "$target/R.java"
done < "$out/deps/packages.txt"
mapfile -t generated < <(find "$out/gen" -name '*.java')
javac --release 11 -cp "$classpath" -d "$out/classes" \
    modules/host/camera-preview/java/CameraBridge.java \
    modules/host/camera-preview/java/CameraService.java \
    android/optional/zxing/com/ziran/app/ZxBarcode.java \
    "$here/Probe.java" "${generated[@]}"
jar cf "$out/probe.jar" -C "$out/classes" .
d8args=(--release --thread-count 1 --min-api 26 --lib "$api")
while IFS= read -r entry; do
    [[ -n $entry ]] && d8args+=(--classpath "$entry")
done < <(find "$out/deps/jars" -name '*.jar'; echo "$zxing")
"$tools/d8" "${d8args[@]}" --output "$out" \
    "$out/probe.jar" "$out/deps/jars"/*.jar "$zxing"
(cd "$out" && zip -q base.apk classes*.dex)
(cd "$out/deps" && zip -q "$out/base.apk" lib/armeabi-v7a/*.so)
"$tools/zipalign" 4 "$out/base.apk" "$out/aligned.apk"
export ANDROID_DEBUG_STORE_PASSWORD=android
"$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
    --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false \
    --out "$out/signed.apk" "$out/aligned.apk"
"$tools/apksigner" verify "$out/signed.apk"
exec 9>"$HOME/.cache/harmony/moto.lock"
flock -w 600 9
[[ $("${moto[@]}" get-serialno) == ZE2223BQZT ]]
[[ -z $("${moto[@]}" shell pm list packages "$package") ]]
"${moto[@]}" install "$out/signed.apk"
trap 'rm -rf "$out"; "${moto[@]}" uninstall "$package" || exit 1' EXIT
echo "packed libs: $(unzip -l "$out/signed.apk" | grep -c ' lib/armeabi-v7a/[^ ]*\.so$')"
"${moto[@]}" shell "ls /data/app/$package*/lib/arm/ 2>&1" || true
"${moto[@]}" shell am force-stop xyz.waozi.sleep.ziran >/dev/null 2>&1 || true
"${moto[@]}" shell am force-stop org.ziranlang.sleep.snapshot >/dev/null 2>&1 || true
"${moto[@]}" shell input keyevent KEYCODE_WAKEUP >/dev/null
"${moto[@]}" shell wm dismiss-keyguard >/dev/null
"${moto[@]}" shell am start -a android.intent.action.MAIN \
    -c android.intent.category.HOME >/dev/null
"${moto[@]}" logcat -c >/dev/null 2>&1 || true
"${moto[@]}" logcat -f /data/local/tmp/cam-probe.log -s CamProbe >/dev/null 2>&1 &
logger=$!
watchdog() {
    while :; do
        "${moto[@]}" shell am force-stop org.ziranlang.sleep.snapshot >/dev/null 2>&1 || true
        sleep 5
    done
}
watchdog &
watcher=$!
timeout 180 "${moto[@]}" shell am instrument -w -r "$package/.Probe" | tee "$out/result"
kill "$watcher" >/dev/null 2>&1 || true
kill "$logger" >/dev/null 2>&1 || true
"${moto[@]}" shell 'cat /data/local/tmp/cam-probe.log 2>/dev/null' > "$out/probe-log" || true
"${moto[@]}" shell rm -f /data/local/tmp/cam-probe.log >/dev/null 2>&1 || true
cat "$out/probe-log"
if ! grep -Fx 'INSTRUMENTATION_CODE: -1' "$out/result"; then
    cat "$out/result"
    "${moto[@]}" logcat -d > "$out/logcat" 2>/dev/null || true
    grep -E 'FATAL EXCEPTION|Process: |AndroidRuntime' "$out/logcat" | head -40 || true
    grep -E 'CamProbe' "$out/logcat" | tail -60 || true
    exit 1
fi
for key in feature nfc contract qr barcode smile probe; do
    grep -F "INSTRUMENTATION_RESULT: $key=PASS" "$out/result"
done
grep -Fx 'INSTRUMENTATION_CODE: -1' "$out/result"
