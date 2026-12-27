#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
here=$PWD
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
tools=$sdk/build-tools/37.0.0
jar=$sdk/platforms/android-36/android.jar
kotlin=${KOTLIN_HOME:-/opt/android-studio-for-platform/plugins/Kotlin/kotlinc}
stdlib=$kotlin/lib/kotlin-stdlib.jar
cache=${GRADLE_USER_HOME:-$HOME/.gradle}/caches/modules-2/files-2.1/org.jetbrains.kotlinx
libs=("$stdlib")
for artifact in kotlinx-coroutines-core-jvm kotlinx-coroutines-android; do
    libs+=("$cache/$artifact/1.10.2/"*/"$artifact-1.10.2.jar")
done
app=org.ziranlang.receiverprobe
driver=org.ziranlang.receiverdriver
moto=(adb -s ZE2223BQZT)
work=$(mktemp -d)
installed=()
cleanup() {
    local status=$?
    cd "$here"
    rm -rf "$work"
    for package in "${installed[@]}"; do
        "${moto[@]}" uninstall "$package" || status=1
    done
    exit "$status"
}
trap cleanup EXIT
cd "$work"
export ANDROID_DEBUG_STORE_PASSWORD=android
package_apk() {
    local name=$1 manifest=$2
    shift 2
    mkdir "$name"
    "$tools/d8" --thread-count 1 --min-api 26 --lib "$jar" --output "$name" "$@"
    "$tools/aapt2" link -I "$jar" --manifest "$manifest" -o "$name/raw.apk"
    (cd "$name" && zip -q -0 raw.apk classes.dex)
    "$tools/zipalign" 4 "$name/raw.apk" "$name/aligned.apk"
    "$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
        --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false \
        --out "$name.apk" "$name/aligned.apk"
    "$tools/apksigner" verify "$name.apk"
}

bash "$kotlin/bin/kotlinc" -J-XX:ActiveProcessorCount=1 -jvm-target 1.8 -no-stdlib -no-reflect \
    -classpath "$jar:$(IFS=:; echo "${libs[*]}")" -d receivers.jar "$here"/*.kt
package_apk app "$here/AndroidManifest.xml" receivers.jar "${libs[@]}"
javac -J-XX:ActiveProcessorCount=1 -J-Xmx128m --release 11 -classpath "$jar" -d . "$here/../Probe.java"
package_apk driver "$here/../Instrumentation.xml" org/ziranlang/receiverdriver/*.class

exec 9>"$HOME/.cache/harmony/moto.lock"
flock -w 600 9
[[ $("${moto[@]}" get-state) == device ]]
for package in "$app" "$driver"; do
    packages=$("${moto[@]}" shell pm list packages "$package")
    [[ -z $packages ]] || { echo "Refusing to replace $package" >&2; exit 1; }
done
"${moto[@]}" install -t app.apk
installed+=("$app")
"${moto[@]}" install -t driver.apk
installed+=("$driver")
marker=kotlinBroadcast$(date +%s%N)
timeout 45 "${moto[@]}" shell am instrument -w -r -e native true -e marker "$marker" "$driver/.Probe" | tee result
grep -Fqx 'INSTRUMENTATION_CODE: -1' result
grep -Fqx 'INSTRUMENTATION_RESULT: nativePending=PASS' result
pid=$(sed -n 's/^INSTRUMENTATION_RESULT: receiverPid=\([0-9]*\)$/\1/p' result)
[[ $pid =~ ^[1-9][0-9]*$ ]]
"${moto[@]}" logcat -d --pid="$pid" -v raw System.out:I '*:S' | sed -n "s/^$marker //p" > events
"$here/verify.sh" events
echo 'PASS native Kotlin cold alarm, warm dispatch, overlapping receivers and recovery'
