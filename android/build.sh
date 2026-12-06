#!/bin/sh
set -eu
cd "$(dirname "$0")/.."

MODE=build
if [ "${1:-}" = install ] || [ "${1:-}" = run ] || [ "${1:-}" = build ]; then
    MODE=$1
    shift
fi
APP=${1:-examples/counter.tsx}
BUILD=${TAO_ANDROID_BUILD:-android/build}
APK=${TAO_ANDROID_APK:-android/build/tao.apk}
MANIFEST=${TAO_ANDROID_MANIFEST:-android/AndroidManifest.xml}
RES=${TAO_ANDROID_RES:-}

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

SQLITE=$BUILD/sqlite
if [ ! -f "$SQLITE/sqlite3.c" ]; then
    mkdir -p "$SQLITE"
    SQLITE_ZIP=$BUILD/sqlite-amalgamation-3540100.zip
    curl -fsSL -o "$SQLITE_ZIP" \
        ${TAO_SQLITE_URL:-https://sqlite.org/2026/sqlite-amalgamation-3540100.zip}
    python3 - "$SQLITE_ZIP" "$SQLITE" <<'PYSQL'
import hashlib, sys, zipfile
from pathlib import Path
zip_path, out = Path(sys.argv[1]), Path(sys.argv[2])
digest = hashlib.sha3_256(zip_path.read_bytes()).hexdigest()
expected = '92281c86e2957f9b9305890f9ac04204caa7b677cc868dc326d942689df28e30'
if digest != expected:
    raise SystemExit('sqlite amalgamation SHA3-256 mismatch: ' + digest)
with zipfile.ZipFile(zip_path) as archive:
    for member in ('sqlite3.c', 'sqlite3.h'):
        name = next(n for n in archive.namelist() if n.endswith('/' + member) or n == member)
        (out / member).write_bytes(archive.read(name))
print('sqlite amalgamation 3.54.1 verified')
PYSQL
    rm -f "$SQLITE_ZIP"
fi

mkdir -p "$BUILD/assets"
case "$APP" in
    *.tao) cp "$APP" "$BUILD/assets/app.tao" ;;
    *.toml)
        make -s build/pack
        python3 - "$APP" "$BUILD" <<'PYGRAPH'
import json, subprocess, sys
from pathlib import Path
app, build = sys.argv[1], sys.argv[2]
subprocess.run(['./tools/tao', 'build', app, '-o', build], check=True,
               stdout=subprocess.DEVNULL)
graph = json.loads((Path(build) / 'graph.json').read_text())
assets = Path(build) / 'assets'
modules = assets / 'modules'
modules.mkdir(parents=True, exist_ok=True)
images = graph['images']
(assets / 'app.tao').write_bytes(Path(images[graph['root']]['path']).read_bytes())
for ident, item in images.items():
    if ident == graph['root']:
        continue
    name = ident.replace('/', '+') + ('.tao' if item['kind'] == 'app' else '.ao')
    (modules / name).write_bytes(Path(item['path']).read_bytes())
print('app.tao + %d module assets' % (len(images) - 1))
PYGRAPH
        ;;
    *) make -s build/pack; build/pack "$APP" -o "$BUILD/assets/app.tao" ;;
esac

CFLAGS="-O2 -fPIC -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Isrc -I$SQLITE -I$NDK/sources/android/native_app_glue"
SOURCES="src/platform/android/main.c src/bundle.c src/bundle_read.c src/layout.c src/accessibility.c src/vm.c src/module.c src/instance.c src/platform/android/render.c src/platform/android/accessibility.c src/platform/posix/data.c"
GLUE=$NDK/sources/android/native_app_glue/android_native_app_glue.c

for abi in armeabi-v7a arm64-v8a; do
    case $abi in
        armeabi-v7a) cc=armv7a-linux-androideabi21-clang ;;
        arm64-v8a) cc=aarch64-linux-android21-clang ;;
    esac
    out=$BUILD/libs/$abi
    mkdir -p "$out"
    echo "building $abi"
    "$TOOLCHAIN/$cc" $CFLAGS -shared -Wl,-soname,libtao.so -Wl,-s \
        -o "$out/libtao.so" $SOURCES "$SQLITE/sqlite3.c" "$GLUE" -landroid -llog -lm
done

rm -rf $BUILD/classes $BUILD/dex
mkdir -p $BUILD/classes $BUILD/dex
find android/java -type f -name '*.java' >$BUILD/java-sources
javac -classpath "$JAR" -d $BUILD/classes @$BUILD/java-sources
"$BT/d8" --release --min-api 21 --lib "$JAR" \
    --output $BUILD/dex $(find $BUILD/classes -type f -name '*.class')

rm -rf $BUILD/apk
mkdir -p $BUILD/apk/lib/armeabi-v7a $BUILD/apk/lib/arm64-v8a
cp $BUILD/libs/armeabi-v7a/libtao.so $BUILD/apk/lib/armeabi-v7a/
cp $BUILD/libs/arm64-v8a/libtao.so $BUILD/apk/lib/arm64-v8a/

if [ -n "$RES" ]; then
    "$BT/aapt2" compile --dir "$RES" -o "$BUILD/resources.zip"
fi

"$BT/aapt2" link -o $BUILD/tao-unsigned.apk \
    -I "$JAR" \
    --manifest "$MANIFEST" \
    ${RES:+"$BUILD/resources.zip"} \
    -A "$BUILD/assets" \
    --min-sdk-version 21 --target-sdk-version 35 \
    --version-code 1 --version-name 0.1 \
    ${TAO_ANDROID_PACKAGE:+--rename-manifest-package "$TAO_ANDROID_PACKAGE"}

(cd $BUILD/dex && zip -q ../tao-unsigned.apk classes.dex)

(cd $BUILD/apk && zip -q -r ../tao-unsigned.apk lib)

"$BT/zipalign" -f 4 $BUILD/tao-unsigned.apk $BUILD/tao-aligned.apk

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
    --out $APK $BUILD/tao-aligned.apk

"$BT/apksigner" verify "$APK"
echo "built $APK"

if [ "$MODE" = build ]; then
    exit 0
fi

SERIAL=${ANDROID_SERIAL:-$(adb devices | awk 'NR == 2 { print $1 }')}
test -n "$SERIAL" || { echo "no adb device attached" >&2; exit 1; }

adb -s "$SERIAL" install -r -t "$APK"
if [ "$MODE" = run ]; then
    PACKAGE=${TAO_ANDROID_PACKAGE:-com.tao.app}
    adb -s "$SERIAL" shell am force-stop "$PACKAGE"
    adb -s "$SERIAL" shell am start -n "$PACKAGE/com.tao.app.MainActivity"
fi
