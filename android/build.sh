#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
export ZIRAN_ROOT=$PWD
COMPILER_BUILD=${BUILD_DIR:-build}

MODE=build
if [ "${1:-}" = install ] || [ "${1:-}" = run ] || [ "${1:-}" = build ]; then
    MODE=$1
    shift
fi
APP=${1:-examples/two-counters/main.tsx}
# Resolve the owning project exactly as the driver does, including modules.
PROJECT=$(dirname "$(realpath "$APP")")
while [ ! -f "$PROJECT/ziran.toml" ] && [ ! -e "$PROJECT/.git" ]; do
    parent=$(dirname "$PROJECT")
    if [ "$parent" = "$PROJECT" ]; then
        PROJECT=$(dirname "$(realpath "$APP")")
        break
    fi
    PROJECT=$parent
done
CACHE_HOME=${XDG_CACHE_HOME:-$HOME/.cache}
case "$CACHE_HOME" in /*) ;; *) CACHE_HOME=$HOME/.cache ;; esac
project_key=$(printf '%s' "$PROJECT" | sha256sum)
PROJECT_CACHE=$CACHE_HOME/ziran/projects/${project_key%% *}
BUILD_BASE=${ZIRAN_ANDROID_BUILD:-$PROJECT_CACHE/build}
mkdir -p "$BUILD_BASE"
BUILD=$(mktemp -d "$BUILD_BASE/android-XXXXXXXX")
ENTRY=$(basename "$APP")
ENTRY=${ENTRY%.*}
LAYOUT_SOURCES="src/ui/layout/box.c src/ui/layout/scene.c src/ui/layout/text.c src/ui/layout/flex.c src/ui/layout/flex_column.c src/ui/layout/scroll.c src/ui/layout/overlays.c src/ui/layout/controls.c src/ui/layout/images.c src/ui/layout/node.c"
UI_SOURCES="src/zx/ui/host.c src/zx/ui/properties.c src/zx/scene3d_values.c src/zx/ui/tree.c src/zx/ui/input.c src/zx/ui/controls.c src/zx/ui/click.c src/zx/ui/pointer.c src/zx/ui/hover.c src/zx/ui/view.c src/zx/ui/motion.c"
APK=${ZIRAN_ANDROID_APK:-$PROJECT/build/$ENTRY.apk}
mkdir -p "$(dirname "$APK")"
SYMBOLS=${ZIRAN_ANDROID_SYMBOLS:-${APK%.apk}.symbols.zip}
mkdir -p "$(dirname "$SYMBOLS")"
SYMBOLS=$(realpath -m "$SYMBOLS")
MANIFEST=${ZIRAN_ANDROID_MANIFEST:-android/AndroidManifest.xml}
RES=${ZIRAN_ANDROID_RES:-}
TARGET_SDK=${ZIRAN_ANDROID_TARGET_SDK:-35}
VERSION_CODE=${ZIRAN_ANDROID_VERSION_CODE:-1}
VERSION_NAME=${ZIRAN_ANDROID_VERSION_NAME:-0.1}
SIGNING=${ZIRAN_ANDROID_SIGNING:-debug}
case "$SIGNING:$MODE" in
    debug:*|unsigned:build) ;;
    *) echo "select debug signing, or build an unsigned APK without installing" >&2; exit 1 ;;
esac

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

SQLITE=$PROJECT_CACHE/dependencies/sqlite

# Assets are fully regenerated for every build, so drop stale app and module
# images from previous builds before staging the new ones.
rm -rf "$BUILD/assets"
mkdir -p "$BUILD/assets"
case "$APP" in
    *.zx) cp "$APP" "$BUILD/assets/app.zx" ;;
    *.ts|*.tsx|*.lua) ./ziran build "$APP" -o "$BUILD/assets/app.zx" ;;
    *.toml)
        make -s "$COMPILER_BUILD/pack" "$COMPILER_BUILD/zi"
        "$COMPILER_BUILD/zi" android-assets "$APP" -o "$BUILD" >/dev/null
        ;;
    *) echo "expected a TypeScript or Lua source, ZX image or project manifest: $APP" >&2; exit 1 ;;
esac

# A love game's files, staged by its own build, are read from APK assets.
if [ -n "${ZIRAN_ANDROID_ASSETS:-}" ]; then
    cp -R "$ZIRAN_ANDROID_ASSETS"/. "$BUILD/assets/"
fi

OPTIMIZATION=${ZIRAN_ANDROID_OPTIMIZATION:--Os}
case "$OPTIMIZATION" in
    -O2|-Os|-Oz) ;;
    *) echo 'ZIRAN_ANDROID_OPTIMIZATION must be -O2, -Os or -Oz' >&2; exit 1 ;;
esac
CFLAGS="$OPTIMIZATION -gline-tables-only -fPIC -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Isrc -I$NDK/sources/android/native_app_glue -ffunction-sections -fdata-sections -flto=thin -fvisibility=hidden -fno-unwind-tables -fno-asynchronous-unwind-tables"
# Android discovers only JNI and NativeActivity entry points dynamically.
cat >"$BUILD/android-exports.h" <<'EOF'
#include <android/native_activity.h>
__attribute__((visibility("default"))) void ANativeActivity_onCreate(ANativeActivity *, void *, size_t);
EOF
cat >"$BUILD/android-exports.map" <<'EOF'
{ global: Java_*; JNI_OnLoad*; ANativeActivity_onCreate*; local: *; };
EOF
CFLAGS="$CFLAGS -include $BUILD/android-exports.h"
LDFLAGS=""
ACTIVITY=com.ziran.app.MainActivity
MAGIC=$(head -c 4 "$BUILD/assets/app.zx")
USES_THREE=0
case "$MAGIC" in
    ZX02)
        make -s "$COMPILER_BUILD/ziran-compile"
        "$COMPILER_BUILD/ziran-compile" emit-native "$BUILD/assets/app.zx" --functions-only -o "$BUILD/app.c"
        CFLAGS="$CFLAGS -DZIRAN_NATIVE"
        LDFLAGS="-Wl,--no-undefined"
        "$COMPILER_BUILD/ziran-compile" services "$BUILD/assets/app.zx" --sdk-from "$APP" --target android -o "$BUILD"
        CFLAGS="$CFLAGS -Imodules/host -include $BUILD/services.h"
        SOURCES="$BUILD/app.c src/platform/android/zx_host.c src/platform/android/svg.c $UI_SOURCES src/zx/frames.c src/zx/events.c src/zx/styles.c src/ui/text_input.c src/ui/text_layout.c src/ui/masks.c src/ui/select.c src/ui/choice.c src/ui/range.c src/ui/range_values.c src/ui/labels.c src/ui/bounds.c src/ui/scroll.c src/ui/popover.c src/ui/tree.c src/ui/dialog.c src/ui/pointer.c src/ui/damage.c src/zx/value.c src/zx/native.c src/zx/table.c src/zx/lua.c src/zx/async.c src/zx/lua/context.c src/zx/protect.c src/zx/number.c src/zx/load.c src/zx/json.c src/zx/resources.c src/zx/apps.c src/zx/execute.c $LAYOUT_SOURCES src/ui/svg.c src/ui/svg_path.c src/ui/scene3d.c src/ui/scene3d_layout.c src/ui/scene3d_geometry.c src/ui/scene3d_math.c src/ui/scene3d_color.c src/accessibility.c src/ui/css/stylesheet.c src/ui/css/computed.c src/ui/css/selectors.c src/ui/css/values.c src/ui/css/declarations.c src/ui/css/typography.c src/ui/css/shadows.c src/ui/css/media.c src/ui/css/motion.c src/ui/css/motion_spec.c src/ui/css/motion_values.c src/platform/posix/zx_data.c src/platform/posix/host.c src/module.c"
        set --
        while IFS= read -r source; do
            set -- "$@" "$source"
        done <"$BUILD/services.sources"
        while IFS= read -r directory; do
            set -- "$@" -iquote "$directory"
        done <"$BUILD/services.includes"
        ACTIVITY=com.ziran.app.ZxActivity
        MANIFEST=${ZIRAN_ANDROID_MANIFEST:-android/ZxManifest.xml}
        if grep -q '^#define ZIRAN_UI_3D 1$' "$BUILD/app.c"; then
            USES_THREE=1
            SOURCES="$SOURCES modules/three/renderer.c modules/three/surface.c modules/three/png.c modules/three/android.c"
            LDFLAGS="$LDFLAGS -lEGL -lGLESv3 -ljnigraphics"
        fi
        # A love game runs on its own NativeActivity host with a GLES surface.
        if grep -q '/love/window_android.c$' "$BUILD/services.sources"; then
            ACTIVITY=com.ziran.app.LoveActivity
            MANIFEST=${ZIRAN_ANDROID_MANIFEST:-android/LoveManifest.xml}
            GLUE=$NDK/sources/android/native_app_glue/android_native_app_glue.c
            LDFLAGS="$LDFLAGS -lEGL -lGLESv3"
            # love.ui paints Tao views in the game's own surface and provides
            # the UI platform that the Java canvas host provides elsewhere.
            if grep -q '/love/ui_platform.c$' "$BUILD/services.sources"; then
                SOURCES=$(printf '%s\n' $SOURCES | grep -v '^src/platform/android/zx_host.c$' | tr '\n' ' ')
            fi
        else
            GLUE=
        fi
        ;;
    ZX01)
        set --
        SOURCES="src/platform/android/main.c src/bundle.c src/bundle_read.c $LAYOUT_SOURCES src/ui/svg.c src/ui/svg_path.c src/ui/scene3d.c src/ui/scene3d_layout.c src/ui/scene3d_geometry.c src/ui/scene3d_math.c src/ui/scene3d_color.c src/ui/text_layout.c src/ui/select.c src/ui/choice.c src/ui/range.c src/ui/range_values.c src/ui/labels.c src/accessibility.c src/vm.c src/module.c src/instance.c src/platform/android/render.c src/platform/android/accessibility.c src/platform/posix/data.c"
        GLUE=$NDK/sources/android/native_app_glue/android_native_app_glue.c
        ;;
    *) echo "unsupported Android ZX image format: $MAGIC" >&2; exit 1 ;;
esac

# Scalar data builtins and the SQLite provider are explicit requests for SQLite.
# Other hosts leave scalar data unavailable instead of linking an unused store.
SQLITE_SOURCE=
NEEDS_SQLITE=0
if [ "$MAGIC" = ZX01 ]; then
    NEEDS_SQLITE=1
elif grep -q '^#define ZIRAN_SCALAR_DATA 1$' "$BUILD/app.c"; then
    NEEDS_SQLITE=1
    SOURCES="$SOURCES src/platform/posix/data.c"
else
    CFLAGS="$CFLAGS -DZIRAN_NO_SCALAR_DATA"
fi
if [ "$MAGIC" = ZX02 ] && grep -q 'zx_sqlite_register' "$BUILD/services.h"; then
    NEEDS_SQLITE=1
fi
if [ "$NEEDS_SQLITE" = 1 ]; then
    if [ ! -f "$SQLITE/sqlite3.c" ]; then
        mkdir -p "$SQLITE"
        SQLITE_ZIP=$BUILD/sqlite-amalgamation-3540100.zip
        curl -fsSL -o "$SQLITE_ZIP" \
            ${ZIRAN_SQLITE_URL:-https://sqlite.org/2026/sqlite-amalgamation-3540100.zip}
        digest=$(openssl dgst -sha3-256 "$SQLITE_ZIP" | awk '{print $NF}')
        expected=92281c86e2957f9b9305890f9ac04204caa7b677cc868dc326d942689df28e30
        if [ "$digest" != "$expected" ]; then
            echo "sqlite amalgamation SHA3-256 mismatch: $digest" >&2
            exit 1
        fi
        for member in sqlite3.c sqlite3.h; do
            matches=$(unzip -Z1 "$SQLITE_ZIP" | grep -E "(^|/)$member\$" || true)
            count=$(printf '%s\n' "$matches" | grep -c . || true)
            if [ "$count" -ne 1 ]; then
                echo "expected exactly one $member in the sqlite amalgamation archive" >&2
                exit 1
            fi
            name=$(printf '%s\n' "$matches" | head -1)
            unzip -p "$SQLITE_ZIP" "$name" > "$SQLITE/$member"
        done
        echo 'sqlite amalgamation 3.54.1 verified'
        rm -f "$SQLITE_ZIP"
    fi
    CFLAGS="$CFLAGS -I$SQLITE"
    SQLITE_SOURCE=$SQLITE/sqlite3.c
fi
# Compiler declarations describe the portable image, not an Android asset.
rm -f "$BUILD/assets/app.zx.d.ts"

if [ "$MAGIC" = ZX02 ] && [ -s "$BUILD/services.permissions" ]; then
    node --input-type=module - "$MANIFEST" "$BUILD/services.permissions" "$BUILD/AndroidManifest.xml" <<'JS'
import fs from 'node:fs';
const [source,permissions,output] = process.argv.slice(2);
const text = fs.readFileSync(source,'utf8');
const declarations = fs.readFileSync(permissions,'utf8').split('\n').filter(Boolean).map(name => {
    if (!/^[a-zA-Z0-9_.]+$/.test(name)) throw Error('invalid Android permission');
    return `<uses-permission android:name="${name}"/>`;
}).join('\n');
fs.writeFileSync(output,text.replace('</manifest>',declarations+'\n</manifest>'));
JS
    MANIFEST=$BUILD/AndroidManifest.xml
fi

ABIS=${ZIRAN_ANDROID_ABIS:-armeabi-v7a arm64-v8a}
for abi in $ABIS; do
    case $abi in
        armeabi-v7a) cc=armv7a-linux-androideabi21-clang ;;
        arm64-v8a) cc=aarch64-linux-android21-clang ;;
        x86_64) cc=x86_64-linux-android21-clang ;;
        *) echo "unsupported Android ABI: $abi" >&2; exit 1 ;;
    esac
    out=$BUILD/libs/$abi
    mkdir -p "$out"
    echo "building $abi"
    PACKAGE_FLAGS=
    LIBRARY_FLAGS=
    PNG_FLAGS=
    if [ "$USES_THREE" = 1 ]; then
        png=$(sh android/png.sh "$abi" "$NDK")
        PNG_FLAGS="-I$png/include $png/libpng.a -lz"
    fi
    if [ "$MAGIC" = ZX02 ]; then
        make -s "$COMPILER_BUILD/ziran-android-crypto"
        CRYPTO_PREFIX=$("$COMPILER_BUILD/ziran-android-crypto" "$abi" "$NDK" \
            "$BUILD/services.sources" "$BUILD/services.packages")
        PACKAGE_FLAGS=$(sh android/packages.sh "$abi" "$BUILD/services.packages" "$CRYPTO_PREFIX")
        # NDK system libraries come from the sysroot of the minimum API level.
        case $abi in
            armeabi-v7a) triple=arm-linux-androideabi ;;
            arm64-v8a) triple=aarch64-linux-android ;;
            x86_64) triple=x86_64-linux-android ;;
        esac
        system_libraries=$TOOLCHAIN/../sysroot/usr/lib/$triple/21
        while IFS="$(printf '\t')" read -r library module; do
            if [ ! -f "$system_libraries/lib$library.so" ]; then
                echo "$module requires NDK system library $library, which the $abi NDK does not provide" >&2
                exit 1
            fi
            LIBRARY_FLAGS="$LIBRARY_FLAGS -l$library"
        done <"$BUILD/services.libraries"
    fi
    SQLITE_OBJECT=
    if [ -n "$SQLITE_SOURCE" ]; then
        SQLITE_OBJECT=$out/sqlite.o
        "$TOOLCHAIN/$cc" $CFLAGS -include android/sqlite_config.h \
            -c "$SQLITE_SOURCE" -o "$SQLITE_OBJECT"
    fi
    "$TOOLCHAIN/$cc" $CFLAGS $LDFLAGS -shared -Wl,-soname,libziran.so -Wl,--build-id=sha1,--gc-sections,--exclude-libs,ALL,--thinlto-jobs=2 \
        -Wl,--version-script="$BUILD/android-exports.map" \
        -o "$out/libziran.so" $SOURCES "$@" $SQLITE_OBJECT $GLUE $PACKAGE_FLAGS $LIBRARY_FLAGS $PNG_FLAGS -landroid -llog -lm
    mkdir -p "$BUILD/symbols/$abi"
    "$TOOLCHAIN/llvm-objcopy" --only-keep-debug \
        "$out/libziran.so" "$BUILD/symbols/$abi/libziran.so"
    "$TOOLCHAIN/llvm-strip" --strip-unneeded "$out/libziran.so"
done
rm -f "$SYMBOLS"
(cd "$BUILD/symbols" && zip -q -r "$SYMBOLS" .)

rm -rf "$BUILD/classes" "$BUILD/dex"
mkdir -p "$BUILD/classes" "$BUILD/dex"
find android/java -type f -name '*.java' >"$BUILD/java-sources"
if [ "$MAGIC" = ZX02 ]; then
    sed '/^$/d' "$BUILD/services.java" >>"$BUILD/java-sources"
fi
javac -classpath "$JAR" -d "$BUILD/classes" @"$BUILD/java-sources"
"$BT/d8" --release --min-api 21 --lib "$JAR" \
    --output $BUILD/dex $(find $BUILD/classes -type f -name '*.class')

rm -rf "$BUILD/apk"
for abi in $ABIS; do
    mkdir -p "$BUILD/apk/lib/$abi"
    cp "$BUILD/libs/$abi/libziran.so" "$BUILD/apk/lib/$abi/"
done

set --
if [ "$MAGIC" = ZX02 ]; then
    "$BT/aapt2" compile --dir android/res -o "$BUILD/zx-resources.zip"
    set -- "$BUILD/zx-resources.zip"
fi
if [ -n "$RES" ]; then
    "$BT/aapt2" compile --dir "$RES" -o "$BUILD/resources.zip"
    set -- "$@" "$BUILD/resources.zip"
fi

"$BT/aapt2" link -o $BUILD/ziran-unsigned.apk \
    -I "$JAR" \
    --manifest "$MANIFEST" \
    "$@" \
    -A "$BUILD/assets" \
    --min-sdk-version 21 --target-sdk-version "$TARGET_SDK" \
    --version-code "$VERSION_CODE" --version-name "$VERSION_NAME" \
    ${ZIRAN_ANDROID_PACKAGE:+--rename-manifest-package "$ZIRAN_ANDROID_PACKAGE"}

(cd $BUILD/dex && zip -q ../ziran-unsigned.apk classes.dex)

(cd $BUILD/apk && zip -q -r ../ziran-unsigned.apk lib)

"$BT/zipalign" -f 4 $BUILD/ziran-unsigned.apk $BUILD/ziran-aligned.apk

if [ "$SIGNING" = unsigned ]; then
    cp "$BUILD/ziran-aligned.apk" "$APK"
    rm -rf "$BUILD"
    echo "built unsigned $APK"
    exit 0
fi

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
    --out "$APK" "$BUILD/ziran-aligned.apk"

"$BT/apksigner" verify "$APK"
rm -rf "$BUILD"
echo "built $APK"

if [ "$MODE" = build ]; then
    exit 0
fi

SERIAL=${ANDROID_SERIAL:-}
test -n "$SERIAL" || { echo "set ANDROID_SERIAL to the device resolved from the device registry" >&2; exit 1; }

adb -s "$SERIAL" install -r -t "$APK"
if [ "$MODE" = run ]; then
    PACKAGE=${ZIRAN_ANDROID_PACKAGE:-org.ziranlang.app}
    adb -s "$SERIAL" shell am start -n "$PACKAGE/$ACTIVITY"
fi
