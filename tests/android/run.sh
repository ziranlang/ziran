#!/bin/sh
# Android verification for the shared installed-application contract.
#
# Builds two consumer applications that reach the shared installed
# application only through the generic modules/app envelope. A control
# build has no installed-app requests and links no provider.
# Device installs are coordinated separately with the implementation
# coordinator; see modules/app/README.md for the on-device leg.

set -eu
cd "$(dirname "$0")/../.."

SDK=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-$HOME/Android/Sdk}}
AAPT2=$(ls "$SDK"/build-tools/*/aapt2 | sort -V | tail -1)

consumer() {
    name=$1
    package=$2
    build=android/build/$name
    apk=android/build/$name.apk
    echo "== $name with the installed-app binding =="
    ZIRAN_ANDROID_BUILD="$build" ZIRAN_ANDROID_APK=$apk \
    ZIRAN_ANDROID_PACKAGE=$package \
        sh android/build.sh build "tests/android/$name.tsx" >/dev/null
    grep -q zx_installed_apps_prepare "$build/services.h"
    grep -q modules/app/apps/native.c "$build/services.sources"
    if ! unzip -p "$apk" classes.dex | grep -aq InstalledApps; then
        echo "FAIL: $name is missing the InstalledApps client class" >&2
        exit 1
    fi
    if ! "$AAPT2" dump badging "$apk" | grep -q QUERY_ALL_PACKAGES; then
        echo "FAIL: $name is missing the package visibility permission" >&2
        exit 1
    fi
    for abi in ${ZIRAN_ANDROID_ABIS:-armeabi-v7a arm64-v8a}; do
        if ! unzip -p "$apk" "lib/$abi/libziran.so" \
            | grep -aq com/ziran/modules/InstalledApps; then
            echo "FAIL: $name $abi native does not reference the IPC client" >&2
            exit 1
        fi
    done
    echo "$name: provider linked"
}

consumer consumer-a org.ziranlang.consumera
consumer consumer-b org.ziranlang.consumerb

echo "== control build without the installed-app binding =="
(cd examples/two-counters && ../../ziran install >/dev/null)
ZIRAN_ANDROID_BUILD=android/build/control \
ZIRAN_ANDROID_APK=android/build/control.apk \
    sh android/build.sh build examples/two-counters/main.tsx >/dev/null
if grep -q zx_installed_apps_prepare android/build/control/services.h; then
    echo "FAIL: the provider linked without the installed-app binding" >&2
    exit 1
fi
if "$AAPT2" dump badging android/build/control.apk | grep -q QUERY_ALL_PACKAGES; then
    echo "FAIL: the visibility permission was added without the provider" >&2
    exit 1
fi
echo "control: nothing bundled implicitly"
echo "android installed-app ipc verification passed"
