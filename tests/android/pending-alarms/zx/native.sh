#!/bin/bash
# Compile the same Kotlin sources against Android for comparison with the ZX image.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
output=$1
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
jar=$sdk/platforms/android-36/android.jar
tools=$sdk/build-tools/35.0.0
kotlin=${KOTLIN_HOME:-/opt/android-studio-for-platform/plugins/Kotlin/kotlinc}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
bash "$kotlin/bin/kotlinc" -J-XX:ActiveProcessorCount=1 -jvm-target 11 -classpath "$jar" \
    -d app.jar "$here/Schedule.kt" "$here/HueResponses.kt" "$here/../kotlin/AlarmOps.kt"
"$sdk/build-tools/37.0.0/d8" --thread-count 1 --min-api 26 --lib "$jar" --output . app.jar "$kotlin/lib/kotlin-stdlib.jar"
# The native reference uses the framework Activity as the target for the home alias.
sed 's/com\.ziran\.app\.ZxActivity/android.app.Activity/g' "$here/AndroidManifest.xml" > AndroidManifest.xml
"$tools/aapt2" link -I "$jar" --manifest AndroidManifest.xml -o app.apk
zip -q -0 app.apk classes.dex
"$tools/zipalign" 4 app.apk aligned.apk
export ANDROID_DEBUG_STORE_PASSWORD=android
"$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
    --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false --out "$output" aligned.apk
