#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
export ZIRAN_ROOT=$PWD ZIRAN_DISTRIBUTION=direct
here=tests/android/camera
sleep=$(realpath "${1:-../../kryon/sleep}")
app=$sleep/src/main/java/xyz/waozi/sleep
build/ziran-compile source "$here/CameraActivity.kt" "$app/ScanChallenge.kt" "$app/SmileChallenge.kt" -o build/camera-fixture.zx
export ZIRAN_ANDROID_EDITION=standard ZIRAN_ANDROID_GRADLE=$sleep/gradlew
export ZIRAN_ANDROID_MANIFEST=$here/AndroidManifest.xml ZIRAN_ANDROID_ZX_ACTIVITIES=xyz.waozi.sleep.CameraActivity
export ZIRAN_ANDROID_PACKAGE=org.ziranlang.camerazx.test ZIRAN_ANDROID_ABIS=armeabi-v7a
export ZIRAN_ANDROID_MIN_SDK=26 ZIRAN_ANDROID_TARGET_SDK=36
sh android/build.sh build build/camera-fixture.zx
