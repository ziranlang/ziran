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
language=${1:-ts}
case "$language" in
    ts) set -- "$here/handler.ts" ;;
    kotlin) set -- "$here/kotlin/ProbeApp.kt" "$here/kotlin/AlarmReceiver.kt" "$here/kotlin/HueReceiver.kt" ;;
    alarms)
        alarms=tests/android/pending-alarms
        export ZIRAN_ANDROID_PACKAGE=org.ziranlang.pendingalarms.test
        export ZIRAN_ANDROID_ZX_RECEIVERS=$ZIRAN_ANDROID_PACKAGE.AlarmReceiver,$ZIRAN_ANDROID_PACKAGE.HueReceiver,$ZIRAN_ANDROID_PACKAGE.Bedtime
        export ZIRAN_ANDROID_MANIFEST=$alarms/zx/AndroidManifest.xml
        export ZIRAN_ANDROID_ZX_APPLICATION=$ZIRAN_ANDROID_PACKAGE.AlarmApp
        export ZIRAN_ANDROID_ZX_SERVICES=$ZIRAN_ANDROID_PACKAGE.Ringer
        set -- "$alarms/zx/Schedule.kt" "$alarms/zx/HueResponses.kt" "$alarms/kotlin/AlarmOps.kt" ;;
    *) echo 'expected ts, kotlin or alarms' >&2; exit 2 ;;
esac
export ZIRAN_ANDROID_APK=$PWD/build/receiver-device-$language.apk
image=build/receiver-device-$language.zx
make -s -j1 "${BUILD_DIR:-build}/ziran-compile"
"${BUILD_DIR:-build}/ziran-compile" source "$@" -o "$image"
sh android/build.sh build "$image"
unzip -p "$ZIRAN_ANDROID_APK" assets/app.zx | cmp - "$image"
