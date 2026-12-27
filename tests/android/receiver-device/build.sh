#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
here=tests/android/receiver-device
export ZIRAN_ROOT=$PWD ZIRAN_DISTRIBUTION=direct ZIRAN_ANDROID_EDITION=standard
export ZIRAN_ANDROID_ABIS=armeabi-v7a ZIRAN_ANDROID_MIN_SDK=26 ZIRAN_ANDROID_TARGET_SDK=36
export ZIRAN_ANDROID_PACKAGE=org.ziranlang.receiverprobe
export ZIRAN_ANDROID_ZX_RECEIVERS=$ZIRAN_ANDROID_PACKAGE.AlarmReceiver,$ZIRAN_ANDROID_PACKAGE.HueReceiver
export ZIRAN_ANDROID_MANIFEST=$here/kotlin/AndroidManifest.xml
export ZIRAN_ANDROID_ZX_APPLICATION=$ZIRAN_ANDROID_PACKAGE.ProbeApp
export ZIRAN_ANDROID_APK=$PWD/build/receiver-device.apk
image=build/receiver-device.zx
"${BUILD_DIR:-build}/ziran-compile" source "$here/handler.ts" -o "$image"
sh android/build.sh build "$image"
unzip -p "$ZIRAN_ANDROID_APK" assets/app.zx | cmp - "$image"
