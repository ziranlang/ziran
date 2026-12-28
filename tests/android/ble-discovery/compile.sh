#!/bin/bash
# Check the public Kotlin signatures against the SDK and the selected Android host services.
set -euo pipefail
cd "$(dirname "$0")/../../.."
export ZIRAN_ROOT=$PWD
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
kotlin=${KOTLIN_HOME:-/opt/android-studio-for-platform/plugins/Kotlin/kotlinc}
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
source=tests/android/ble-discovery/Discovery.kt
unzip -p "$HOME"/.gradle/caches/modules-2/files-2.1/androidx.core/core/1.18.0/*/core-1.18.0.aar classes.jar > "$out/core.jar"
bash "$kotlin/bin/kotlinc" -J-XX:ActiveProcessorCount=1 -jvm-target 11 \
    -classpath "$sdk/platforms/android-36/android.jar:$out/core.jar" -d "$out/reference.jar" "$source"
build/ziran-compile source "$source" -o "$out/discovery.zx"
build/ziran-compile services "$out/discovery.zx" --sdk-from "$PWD" --target android -o "$out"
grep -F '/ble-discovery/java/BleDiscovery.java' "$out/services.java"
grep -F '/ble-discovery/native.c' "$out/services.sources"
grep -F '/location-settings/java/LocationSettings.java' "$out/services.java"
grep -F '/location-settings/native.c' "$out/services.sources"
grep -Fx 'android.permission.BLUETOOTH_SCAN' "$out/services.permissions"
