#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
here=$PWD/tests/android/receiver-device
language=${1:-ts}
app=org.ziranlang.receiverprobe
case "$language" in
    ts) independent=true ;;
    kotlin) independent=false ;;
    alarms|alarms-native) independent=false; app=org.ziranlang.pendingalarms.test ;;
    *) echo 'expected ts, kotlin, alarms or alarms-native' >&2; exit 2 ;;
esac
apk=$PWD/build/receiver-device-$language.apk
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
tools=$sdk/build-tools/35.0.0
jar=$sdk/platforms/android-36/android.jar
driver=org.ziranlang.receiverdriver
moto=(adb -s ZE2223BQZT)
work=$(mktemp -d)
installed=()
cleanup() {
    cd "$here"
    rm -rf "$work"
    local status=0
    for package in "${installed[@]}"; do
        "${moto[@]}" uninstall "$package" || status=1
    done
    return "$status"
}
trap cleanup EXIT
if [[ $language == alarms-native ]]; then
    apk=$work/native.apk
    bash "$here/../pending-alarms/zx/native.sh" "$apk"
else
    sh "$here/build.sh" "$language"
fi
if [[ $language == alarms* ]]; then here=$PWD/tests/android/pending-alarms/zx; fi
cd "$work"
javac -J-XX:ActiveProcessorCount=1 -J-Xmx128m --release 11 -classpath "$jar" -d . "$here/Probe.java"
"$tools/d8" --thread-count 1 --min-api 26 --lib "$jar" --output . org/ziranlang/receiverdriver/*.class
"$tools/aapt2" link -I "$jar" --manifest "$here/Instrumentation.xml" -o probe.apk
zip -q -0 probe.apk classes.dex
"$tools/zipalign" 4 probe.apk aligned.apk
export ANDROID_DEBUG_STORE_PASSWORD=android
"$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
    --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false --out signed.apk aligned.apk
"$tools/apksigner" verify signed.apk
"$tools/apksigner" verify "$apk"
exec 9>"$HOME/.cache/harmony/moto.lock"
flock -w 600 9
[[ $("${moto[@]}" get-state) == device ]]
for package in "$app" "$driver"; do
    packages=$("${moto[@]}" shell pm list packages "$package")
    [[ -z $packages ]] || { echo "Refusing to replace $package" >&2; exit 1; }
done
"${moto[@]}" install -t "$apk"
installed+=("$app")
"${moto[@]}" install -t signed.apk
installed+=("$driver")
check_idle() {
    "${moto[@]}" shell dumpsys audio | awk '
        /Audio Focus stack entries/ { stack=1; next }
        stack && /No external focus policy/ { stack=0; seen=1; next }
        stack && NF { busy=1 }
        /In ring or call: false/ { idle=1 }
        END { exit !(seen && idle && !busy && !stack) }
    ' || { echo 'Cannot confirm idle audio focus and phone state' >&2; exit 1; }
}
if [[ $language == alarms* ]]; then check_idle; fi
marker=zxBroadcast$(date +%s%N)
timeout 45 "${moto[@]}" shell am instrument -w -r -e independent "$independent" -e marker "$marker" "$driver/.Probe" | tee result
grep -Fqx 'INSTRUMENTATION_CODE: -1' result
if [[ $language == alarms* ]]; then
    grep -Fqx 'INSTRUMENTATION_RESULT: alarms=PASS' result
    grep -Fqx 'INSTRUMENTATION_RESULT: callbacks=2' result
    grep -Fqx 'INSTRUMENTATION_RESULT: clock=PASS' result
    check_idle
    grep -Fqx 'INSTRUMENTATION_RESULT: playback=PASS' result
    grep -Fqx 'INSTRUMENTATION_RESULT: focus=PASS' result
    grep -Fqx 'INSTRUMENTATION_RESULT: motion=PASS' result
    grep -Fqx 'INSTRUMENTATION_RESULT: ringer=PASS' result
    grep -Fqx 'INSTRUMENTATION_RESULT: notification=PASS' result
    grep -Fqx 'INSTRUMENTATION_RESULT: awake=PASS' result
    echo "PASS $language scheduling, cancellation, clock, playback, audio focus, foreground dismissal and wake confirmation"
    exit 0
fi
if $independent; then grep -Fqx 'INSTRUMENTATION_RESULT: independent=PASS' result; fi
pid=$(sed -n 's/^INSTRUMENTATION_RESULT: receiverPid=\([0-9]*\)$/\1/p' result)
[[ $pid =~ ^[1-9][0-9]*$ ]]
"${moto[@]}" logcat -d --pid="$pid" -v raw Ziran:I '*:S' | grep -F "$marker " > events
if [[ $language == kotlin ]]; then
    sed "s/^$marker //" events > kotlin-events
    bash "$here/kotlin/verify.sh" kotlin-events
else
    printf '%s\n' "$marker cold FIRE" "$marker warm CHECK" "$marker frame 2" "$marker frame 1" "$marker frame 0" "$marker warm Hue" \
    "$marker overlapping receivers" "$marker frame 1" "$marker frame 0" "$marker recovered" | diff -u - events
fi
echo 'PASS scheduled cold Android alarm, warm dispatch, overlap and deadline recovery'
