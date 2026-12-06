#!/bin/sh
set -eu
cd "$(dirname "$0")/.."

MODE=build
if [ "${1:-}" = install ] || [ "${1:-}" = run ]; then
    MODE=$1
    shift
fi
APP=${1:-examples/counter.tsx}

SDK=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-$HOME/Android/Sdk}}
NDK=${ANDROID_NDK_HOME:-$(ls -d "$SDK"/ndk/* 2>/dev/null | sort -V | tail -1)}
BT=$(ls -d "$SDK"/build-tools/* 2>/dev/null | sort -V | tail -1)
PLATFORM=$(ls -d "$SDK"/platforms/android-* 2>/dev/null | sort -V | tail -1)
JAR=$PLATFORM/android.jar
HOST=linux-x86_64
TOOLCHAIN=$NDK/toolchains/llvm/prebuilt/$HOST/bin

test -d "$NDK" || { echo "Android NDK not found under $SDK/ndk" >&2; exit 1; }
test -d "$BT" || { echo "Android build-tools not found under $SDK/build-tools" >&2; exit 1; }
test -f "$JAR" || { echo "Android platform jar not found: $JAR" >&2; exit 1; }

make -s build/pack
mkdir -p android/build/assets
build/pack "$APP" -o android/build/assets/app.tao

CFLAGS="-O2 -fPIC -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Isrc -I$NDK/sources/android/native_app_glue"
SOURCES="src/platform/android/main.c src/bundle.c src/bundle_read.c src/layout.c src/accessibility.c src/vm.c src/platform/android/render.c src/platform/android/accessibility.c"
GLUE=$NDK/sources/android/native_app_glue/android_native_app_glue.c

for abi in armeabi-v7a arm64-v8a; do
    case $abi in
        armeabi-v7a) cc=armv7a-linux-androideabi21-clang ;;
        arm64-v8a) cc=aarch64-linux-android21-clang ;;
    esac
    out=android/build/libs/$abi
    mkdir -p "$out"
    echo "building $abi"
    "$TOOLCHAIN/$cc" $CFLAGS -shared -Wl,-soname,libtao.so -Wl,-s \
        -o "$out/libtao.so" $SOURCES "$GLUE" -landroid -llog -lm
done

rm -rf android/build/classes android/build/dex
mkdir -p android/build/classes android/build/dex
find android/java -type f -name '*.java' >android/build/java-sources
javac -classpath "$JAR" -d android/build/classes @android/build/java-sources
"$BT/d8" --release --min-api 21 --lib "$JAR" \
    --output android/build/dex $(find android/build/classes -type f -name '*.class')

rm -rf android/build/apk
mkdir -p android/build/apk/lib/armeabi-v7a android/build/apk/lib/arm64-v8a
cp android/build/libs/armeabi-v7a/libtao.so android/build/apk/lib/armeabi-v7a/
cp android/build/libs/arm64-v8a/libtao.so android/build/apk/lib/arm64-v8a/

"$BT/aapt2" link -o android/build/tao-unsigned.apk \
    -I "$JAR" \
    --manifest android/AndroidManifest.xml \
    -A android/build/assets \
    --min-sdk-version 21 --target-sdk-version 35 \
    --version-code 1 --version-name 0.1

(cd android/build/dex && zip -q ../tao-unsigned.apk classes.dex)

(cd android/build/apk && zip -q -r ../tao-unsigned.apk lib)

"$BT/zipalign" -f 4 android/build/tao-unsigned.apk android/build/tao-aligned.apk

KS=$HOME/.android/debug.keystore
if [ ! -f "$KS" ]; then
    KEYTOOL=$(command -v keytool 2>/dev/null || echo /usr/lib/jvm/default-java/bin/keytool)
    "$KEYTOOL" -genkeypair -keystore "$KS" -storepass android \
        -alias androiddebugkey -keypass android \
        -dname "CN=Android Debug,O=Android,C=US" \
        -keyalg RSA -keysize 2048 -validity 10000
fi

"$BT/apksigner" sign \
    --ks "$KS" --ks-key-alias androiddebugkey \
    --ks-pass pass:android --key-pass pass:android \
    --out android/build/tao.apk android/build/tao-aligned.apk

echo "built android/build/tao.apk"

if [ "$MODE" = build ]; then
    exit 0
fi

SERIAL=${ANDROID_SERIAL:-$(adb devices | awk 'NR == 2 { print $1 }')}
test -n "$SERIAL" || { echo "no adb device attached" >&2; exit 1; }

adb -s "$SERIAL" install -r -t android/build/tao.apk
if [ "$MODE" = run ]; then
    adb -s "$SERIAL" shell am force-stop com.tao.app
    adb -s "$SERIAL" shell am start -n com.tao.app/com.tao.app.MainActivity
fi
