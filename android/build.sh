#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
export ZIRAN_ROOT=$PWD
COMPILER_BUILD=${BUILD_DIR:-build}
# Keep shared objects and ThinLTO entries leased throughout the build, just as
# the Linux native cache does, including the intervals between compiler jobs.
if [ -z "${ZIRAN_CACHE_LEASE_FD+x}" ]; then
    make -s "$COMPILER_BUILD/ziran-cache"
    exec "$COMPILER_BUILD/ziran-cache" sh android/build.sh "$@"
fi

MODE=build
if [ "${1:-}" = install ] || [ "${1:-}" = run ] || [ "${1:-}" = build ]; then
    MODE=$1
    shift
fi
EDITION=${ZIRAN_ANDROID_EDITION:-standard}
BUNDLE=${ZIRAN_ANDROID_BUNDLE:-}
case "$EDITION" in
    standard|fdroid|gplay) ;;
    *) echo 'ZIRAN_ANDROID_EDITION must be standard, fdroid or gplay' >&2; exit 1 ;;
esac
COMPRESSION=${ZIRAN_ANDROID_COMPRESSION:-standard}
case "$COMPRESSION" in
    standard) ;;
    maximum)
        if [ "$EDITION" = gplay ]; then
            echo 'The gplay edition uses Gradle packaging with standard compression' >&2
            exit 1
        fi
        ZIP_MAX=$(command -v 7z) || { echo 'maximum APK compression requires 7z' >&2; exit 1; }
        ;;
    *) echo 'ZIRAN_ANDROID_COMPRESSION must be standard or maximum' >&2; exit 1 ;;
esac
APP=${1:-examples/two-counters/main.tsx}
RUNNER=${ZIRAN_ANDROID_RUNNER:-0}
case "$RUNNER" in
    0|1) ;;
    *) echo 'ZIRAN_ANDROID_RUNNER must be 0 or 1' >&2; exit 1 ;;
esac
EXECUTION=${ZIRAN_ANDROID_EXECUTION:-aot}
if [ "$RUNNER" = 1 ]; then
    EXECUTION=${ZIRAN_ANDROID_EXECUTION:-runner}
fi
case "$EXECUTION" in
    aot|runner) ;;
    *) echo 'ZIRAN_ANDROID_EXECUTION must be aot or runner' >&2; exit 1 ;;
esac
if [ "$RUNNER" = 1 ]; then
    if [ "$EXECUTION" != runner ]; then
        echo 'The document runner requires ZIRAN_ANDROID_EXECUTION=runner' >&2
        exit 1
    fi
    ZIRAN_ANDROID_PACKAGE=${ZIRAN_ANDROID_PACKAGE:-org.ziranlang.runner}
    ZIRAN_ANDROID_MANIFEST=zx-runner/android/AndroidManifest.xml
fi
# Resolve the owning project exactly as the driver does, including modules.
PROJECT=$(dirname "$(realpath "$APP")")
# Source archives of the document runner have no .git directory. Its checked
# capability profile selects services without compiling a guest into the APK.
LOCKED_RUNNER=0
if [ "$RUNNER" = 1 ] && [ "${RUNNER_STANDALONE:-}" = 1 ]; then
    LOCKED_RUNNER=1
    PROJECT=$(realpath zx-runner)
fi
while [ "$LOCKED_RUNNER" = 0 ] && [ ! -f "$PROJECT/ziran.toml" ] && [ ! -e "$PROJECT/.git" ]; do
    parent=$(dirname "$PROJECT")
    if [ "$parent" = "$PROJECT" ]; then
        echo "Android build requires an owning ziran.toml or Git repository for $APP" >&2
        exit 1
    fi
    PROJECT=$parent
done
CACHE_HOME=${XDG_CACHE_HOME:-$HOME/.cache}
case "$CACHE_HOME" in
    /*) ;;
    *) echo 'XDG_CACHE_HOME must be an absolute path' >&2; exit 1 ;;
esac
project_key=$(printf '%s' "$PROJECT" | sha256sum)
PROJECT_CACHE=$CACHE_HOME/ziran/projects/${project_key%% *}
# Use one Android target directory inside the owning project's normal build/.
# Keep its lock outside staging so regeneration cannot replace a held lock.
prepare_build_directory() {
    BUILD=$(realpath -m "$PROJECT/build/android")
    if [ -n "${ZIRAN_ANDROID_BUILD:-}" ] &&
       [ "$(realpath -m "$ZIRAN_ANDROID_BUILD")" != "$BUILD" ]; then
        echo "Android builds use $BUILD; remove ZIRAN_ANDROID_BUILD" >&2
        return 1
    fi
    mkdir -p "$PROJECT/build" "$BUILD"
    exec 7>"$PROJECT/build/.android-build.lock"
    flock 7 || return 1
    # A previous ABI selection or failed job must not contribute stale libraries,
    # symbols or failure sentinels to the next invocation. Other build targets
    # and the project's final images/APKs remain outside this staging directory.
    # Play packaging copies Java sources exclusively; regenerate its source
    # tree while preserving Gradle's normal incremental outputs.
    for directory in assets libs symbols apk classes dex launcher-res manifest-tree gplay/src; do
        rm -rf "$BUILD/$directory"
    done
    rm -f "$BUILD/app.ll" "$BUILD/units.list" "$BUILD/resources.ids" "$BUILD"/module-*.ll "$BUILD"/bindings-*.ll
}
prepare_build_directory
ENTRY=$(basename "$APP")
ENTRY=${ENTRY%.*}
APK=${ZIRAN_ANDROID_APK:-$PROJECT/build/$ENTRY.apk}
OUTPUT=${BUNDLE:-$APK}
mkdir -p "$(dirname "$OUTPUT")"
case "$OUTPUT" in
    *.aab) symbol_base=${OUTPUT%.aab} ;;
    *) symbol_base=${OUTPUT%.apk} ;;
esac
SYMBOLS=${ZIRAN_ANDROID_SYMBOLS:-$symbol_base.symbols.zip}
mkdir -p "$(dirname "$SYMBOLS")"
SYMBOLS=$(realpath -m "$SYMBOLS")
RES=${ZIRAN_ANDROID_RES:-}
TARGET_SDK=${ZIRAN_ANDROID_TARGET_SDK:-35}
VERSION_CODE=${ZIRAN_ANDROID_VERSION_CODE:-1}
VERSION_NAME=${ZIRAN_ANDROID_VERSION_NAME:-0.1}
SIGNING=${ZIRAN_ANDROID_SIGNING:-debug}
case "$SIGNING:$MODE" in
    debug:*|unsigned:build) ;;
    *) echo "select debug signing, or build an unsigned APK without installing" >&2; exit 1 ;;
esac
if [ -n "$BUNDLE" ] && [ "$EDITION:$SIGNING:$MODE" != gplay:unsigned:build ]; then
    echo 'ZIRAN_ANDROID_BUNDLE requires the gplay edition and unsigned build mode' >&2
    exit 1
fi

android_launcher() {
    badging=$("$BT/aapt2" dump badging "$APK") || return 1
    launcher=$(printf '%s\n' "$badging" | sed -n "s/^launchable-activity: name='\\([^']*\\)'.*/\\1/p")
    case "$launcher" in
        ''|*[!a-zA-Z0-9_.$]*) echo 'expected one Android launcher activity' >&2; return 1 ;;
    esac
    printf '%s\n' "$launcher"
}

install_apk() {
    if [ "$MODE" = build ]; then
        return
    fi
    SERIAL=${ANDROID_SERIAL:-}
    test -n "$SERIAL" || { echo "set ANDROID_SERIAL to the device resolved from the device registry" >&2; exit 1; }
    if [ "$MODE" = run ] && [ -n "${ZIRAN_ANDROID_NAMESPACE:-}" ]; then
        # A variant's installed package and launcher namespace can differ.
        ACTIVITY=$(android_launcher)
    fi
    adb -s "$SERIAL" install -r -t "$APK"
    if [ "$MODE" = run ]; then
        adb -s "$SERIAL" shell am start -n "'$1/$ACTIVITY'"
    fi
}

SDK=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-$HOME/Android/Sdk}}
NDK=${ANDROID_NDK_HOME:-$(ls -d "$SDK"/ndk/* 2>/dev/null | sort -V | tail -1)}
case "$NDK" in /*|"") ;; *) NDK=$PWD/$NDK ;; esac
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
IMAGE=$BUILD/app-portable.zx
# One build identity controls package selection and portable metadata.
case "$EDITION" in
    standard) export ZIRAN_DISTRIBUTION=direct ;;
    fdroid|gplay) export ZIRAN_DISTRIBUTION="$EDITION" ;;
esac
if [ "$LOCKED_RUNNER" = 1 ]; then
    python3 zx-runner/android/profile.py "$APP" "$BUILD" "$ZIRAN_DISTRIBUTION"
    IMAGE=
else
    case "$APP" in
        *.zx) cp "$APP" "$IMAGE" ;;
        *.kt)
            make -s "$COMPILER_BUILD/ziran-compile"
            python3 -B android/kotlin.py "$APP" -o "$IMAGE"
            ;;
        *.ts|*.tsx|*.lua) ./ziran build "$APP" --target "${ZIRAN_ANDROID_IMAGE_TARGET:-zx}" -o "$IMAGE" ;;
        *) echo "expected a Kotlin, TypeScript or Lua source or a .zx image: $APP" >&2; exit 1 ;;
    esac

    # A love game's files, staged by its own build, are read from APK assets.
    python3 tools/check-distribution.py "$IMAGE" "$ZIRAN_DISTRIBUTION" "${ZIRAN_WALT_PAY:-0}"
fi
if [ -n "${ZIRAN_ANDROID_ASSETS:-}" ]; then
    cp -R "$ZIRAN_ANDROID_ASSETS"/. "$BUILD/assets/"
fi

OPTIMIZATION=${ZIRAN_ANDROID_OPTIMIZATION:--Os}
case "$OPTIMIZATION" in
    -O2|-Os|-Oz) ;;
    *) echo 'ZIRAN_ANDROID_OPTIMIZATION must be -O2, -Os or -Oz' >&2; exit 1 ;;
esac
LTO_FLAGS="$OPTIMIZATION -gline-tables-only -fPIC -ffunction-sections -fdata-sections -flto=thin"
LTO_FLAGS="$LTO_FLAGS -fvisibility=hidden -fno-unwind-tables -fno-asynchronous-unwind-tables"
CFLAGS="$LTO_FLAGS -std=gnu11 -Wall -Wextra -Wno-unused-parameter"
# Android discovers only JNI and NativeActivity entry points dynamically.
cat >"$BUILD/android-exports.h" <<'EOF'
#ifndef __ASSEMBLER__
#include <android/native_activity.h>
__attribute__((visibility("default"))) void ANativeActivity_onCreate(ANativeActivity *, void *, size_t);
#endif
EOF
cat >"$BUILD/android-exports.map" <<'EOF'
{ global: Java_*; JNI_OnLoad*; ANativeActivity_onCreate*; local: *; };
EOF
LDFLAGS=""
USES_THREE=0
if [ -n "$IMAGE" ]; then
    image_format=$(head -c 4 "$IMAGE")
    case "$image_format" in
        ZX01) ;;
        *)
            echo "$APP: Android requires a current ZX image. Rebuild the app from source with ./ziran build." >&2
            exit 1 ;;
    esac
    case "$APP" in *.kt) ;; *) make -s "$COMPILER_BUILD/ziran-compile" ;; esac
fi
if [ "$EXECUTION" = runner ]; then
    # Providers are native and cached; app instructions stay in the portable image.
    CFLAGS="$CFLAGS -DZIRAN_ANDROID_RUNNER"
    if [ "$RUNNER" != 1 ]; then
        CFLAGS="$CFLAGS -DZIRAN_ANDROID_APP_RUNNER"
    fi
    APP_SOURCE=src/zx/launch.c
    # The app checks a function only at its first call. Refuse a damaged image here;
    # emit-native checks it in the other mode.
    if [ -n "$IMAGE" ]; then
        "$COMPILER_BUILD/ziran-compile" inspect "$IMAGE" >/dev/null
    fi
else
    APP_SOURCE=$BUILD/app.ll
    CFLAGS="$CFLAGS -DZIRAN_NATIVE"
    "$COMPILER_BUILD/ziran-compile" emit-native "$IMAGE" --functions-only --units -o "$BUILD"
fi
if [ "$RUNNER" != 1 ]; then
    cp "$IMAGE" "$BUILD/assets/app.zx"
fi
if [ -n "${ZIRAN_ANDROID_RECEIPT:-}" ]; then
    node --input-type=module - "$BUILD/assets" "$ZIRAN_ANDROID_RECEIPT" <<'JS'
import fs from 'node:fs';
import path from 'node:path';
import {createHash} from 'node:crypto';

const [assets, receiptName] = process.argv.slice(2);
const parts = receiptName.split('/');
if (receiptName.includes('\\') || parts.some(part => !part || part === '.' || part === '..')) {
    throw Error('ZIRAN_ANDROID_RECEIPT must name a relative asset file');
}
const root = fs.realpathSync(assets);
const receiptPath = fs.realpathSync(path.join(root, ...parts));
if (!receiptPath.startsWith(root + path.sep) || !fs.statSync(receiptPath).isFile()) {
    throw Error('Android receipt must be a file in the staged assets');
}
const receipt = JSON.parse(fs.readFileSync(receiptPath, 'utf8'));
if (!receipt || typeof receipt !== 'object' || Array.isArray(receipt)) {
    throw Error('Android receipt must be a JSON object');
}
const file = 'app.zx';
const image = path.join(root, file);
const hash = createHash('sha256');
for await (const chunk of fs.createReadStream(image)) hash.update(chunk);
receipt.runtime = {file, sha256: hash.digest('hex'), bytes: fs.statSync(image).size};
fs.writeFileSync(receiptPath, JSON.stringify(receipt, null, 2) + '\n');
JS
fi
LDFLAGS="-Wl,--no-undefined"
if [ -n "$IMAGE" ]; then
    "$COMPILER_BUILD/ziran-compile" services "$IMAGE" --sdk-from "$APP" --target android -o "$BUILD"
fi
if [ "$EDITION" = gplay ]; then
    # A program without services gets the registry of its own Host package or the SDK's.
    if ! grep -q '/host/services\.c$' "$BUILD/services.sources"; then
        printf '%s\n' "$ZIRAN_ROOT/modules/host/services.c" >>"$BUILD/services.sources"
    fi
    printf '%s\n' "$ZIRAN_ROOT/modules/host/android.c" >>"$BUILD/services.sources"
    printf '%s\n' "$ZIRAN_ROOT/modules/host/play-billing/native.c" >>"$BUILD/services.sources"
    printf '%s\n' "$ZIRAN_ROOT/modules/host/play-billing/java/PlayBilling.java" >>"$BUILD/services.java"
    cat >>"$BUILD/services.h" <<'EOF'
#ifndef __ASSEMBLER__
void zx_play_billing_prepare(ZxRuntime *, void *);
static inline void zx_prepare_play_services(ZxRuntime *runtime, void *platform) {
    zx_prepare_services(runtime, platform);
    zx_play_billing_prepare(runtime, platform);
}
#undef ZIRAN_PREPARE_SERVICES
#define ZIRAN_PREPARE_SERVICES zx_prepare_play_services
#endif
EOF
fi
# Only images that select a barcode or camera service need ZXing in their class path and dex.
ZXING_JAR=
export ZXING_JAR
if grep -Eq '/(barcode/java/Barcode|camera-preview/java/CameraService)\.java$' "$BUILD/services.java"; then
    ZXING_JAR=$(sh android/zxing.sh "$PROJECT_CACHE/dependencies")
    echo android/optional/zxing/com/ziran/app/ZxBarcode.java >>"$BUILD/services.java"
fi
# Gradle resolves library archives with their manifests, resources and native code.
USES_MAVEN=0
if [ -s "$BUILD/services.maven" ]; then
    USES_MAVEN=1
    if [ "$EDITION" = fdroid ] || [ "$COMPRESSION" = maximum ]; then
        echo 'Maven libraries need the standard or gplay edition with standard compression:' >&2
        cat "$BUILD/services.maven" >&2
        exit 1
    fi
fi
# Services and Host's native descriptor both name the registry. Link it once.
awk '!seen[$0]++' "$BUILD/services.sources" >"$BUILD/services.unique"
mv "$BUILD/services.unique" "$BUILD/services.sources"
# The React document component uses the SDK's script-free HTML parser.
ANDROID_HTML=
if grep -q '/ReactPlatform.java$' "$BUILD/services.java"; then
    ANDROID_HTML=1
fi
RUNTIME_SOURCES=$(make -s --no-print-directory android-runtime-sources ANDROID_HTML="$ANDROID_HTML")
# An explicitly selected JSON provider supplies the same host codec. Keep the
# selected package's source and link exactly one copy into the Android host.
if grep -q '/json/host.c$' "$BUILD/services.sources"; then
    RUNTIME_SOURCES=$(printf '%s\n' "$RUNTIME_SOURCES" | sed 's@modules/json/host.c@@g')
fi
# One application links text patterns only when it needs them.
if [ "$RUNNER" != 1 ] && ! grep -q '^#define ZIRAN_APP_PATTERNS 1$' "$BUILD/services.h"; then
    RUNTIME_SOURCES=$(printf '%s\n' "$RUNTIME_SOURCES" |
        sed 's@src/zx/pattern\.c src/pcre2\.c@src/zx/pattern_missing.c@')
fi
SOURCES="src/platform/android/zx_host.c src/platform/android/svg.c src/platform/android/tiny_png.c src/platform/android/gpu.c src/platform/gpu/scene.c src/platform/gpu/pace.c src/platform/gpu/renderer.c src/platform/gpu/pictures.c src/platform/gpu/three_snapshot.c src/runtime/threading.c $RUNTIME_SOURCES"
LDFLAGS="${LDFLAGS:-} -lEGL -lGLESv3"
ACTIVITY=com.ziran.app.ZxActivity
if [ "$RUNNER" = 1 ]; then
    ACTIVITY=com.ziran.app.RunnerActivity
fi
if [ "$EXECUTION" = aot ]; then
    SOURCES="$SOURCES src/zx/compiled.c"
fi
# Development only. A pinned guest starts in the portable executor in either
# mode. Loading LLVM is deferred until after input and measured heat.
GUEST_LLVM=${ZIRAN_ANDROID_GUEST_LLVM:-}
GUEST_PROFILE=${ZIRAN_ANDROID_GUEST_PROFILE:-0}
MIN_SDK=${ZIRAN_ANDROID_MIN_SDK:-21}
case "$MIN_SDK" in
    *[!0-9]*|0*) echo 'invalid ZIRAN_ANDROID_MIN_SDK' >&2; exit 1 ;;
esac
if ! [ "$MIN_SDK" -ge 21 ] || ! [ "$MIN_SDK" -le "$TARGET_SDK" ]; then
    echo 'ZIRAN_ANDROID_MIN_SDK must be between 21 and the target SDK' >&2
    exit 1
fi
if [ -n "$GUEST_LLVM" ] || [ "$GUEST_PROFILE" != 0 ]; then
    if [ "$SIGNING:$EDITION:$RUNNER" != debug:standard:0 ] ||
       ! grep -q '/embedded-app/embedded.c$' "$BUILD/services.sources"; then
        echo 'Guest profiling requires a standard debug host with embedded-app' >&2
        exit 1
    fi
    CFLAGS="$CFLAGS -DZIRAN_GUEST_PROFILE"
    SOURCES="$SOURCES src/zx/guest.c"
    if [ -n "$GUEST_LLVM" ]; then
        GUEST_LLVM=$(realpath "$GUEST_LLVM")
        CFLAGS="$CFLAGS -DZIRAN_GUEST_LLVM"
        SOURCES="$SOURCES src/compiler/codegen/native/llvm.c"
        LDFLAGS="$LDFLAGS -ldl"
        if [ "$MIN_SDK" -lt 28 ]; then MIN_SDK=28; fi
    fi
fi
MANIFEST=${ZIRAN_ANDROID_MANIFEST:-android/ZxManifest.xml}
if [ "$RUNNER" != 1 ] && grep -q '^#define ZIRAN_APP_UI_3D 1$' "$BUILD/services.h"; then
    USES_THREE=1
    SOURCES="$SOURCES modules/three/renderer.c modules/three/surface.c modules/three/png.c modules/three/android.c"
    LDFLAGS="$LDFLAGS -lEGL -lGLESv3"
fi
# A love game runs on its own NativeActivity host with a GLES surface.
if grep -q '/love/window_android.c$' "$BUILD/services.sources"; then
    if [ "$RUNNER" = 1 ]; then
        echo 'The Android document runner uses Canvas. A LÖVE profile requires its own NativeActivity.' >&2
        exit 1
    fi
    python3 android/check_activity.py "$(grep '/love/window_android.c$' "$BUILD/services.sources")"
    ACTIVITY=com.ziran.app.LoveActivity
    MANIFEST=${ZIRAN_ANDROID_MANIFEST:-android/LoveManifest.xml}
    GLUE=$NDK/sources/android/native_app_glue/android_native_app_glue.c
    LDFLAGS="$LDFLAGS -lEGL -lGLESv3"
    # love.ui paints Ziran views in the game's own surface and provides
    # the UI platform that the Java canvas host provides elsewhere.
    if grep -q '/love/ui_platform.c$' "$BUILD/services.sources"; then
        SOURCES=$(printf '%s\n' $SOURCES | grep -v '^src/platform/android/\(zx_host\|tiny_png\).c$' | tr '\n' ' ')
    fi
else
    GLUE=
fi

USES_AVIF=0
if [ -n "$(find "$BUILD/assets" -type f -iname '*.avif' -print -quit)" ] ||
    { [ -n "$IMAGE" ] && LC_ALL=C grep -aqF 'image/avif' "$IMAGE"; }; then
    USES_AVIF=1
    SOURCES="$SOURCES modules/avif/decode.c"
fi

# Canvas writes live RGBA frames into Android bitmaps. Three reads texture pixels.
case " $SOURCES " in
    *' src/platform/android/zx_host.c '*|*' modules/three/android.c '*) LDFLAGS="$LDFLAGS -ljnigraphics" ;;
esac
case " $SOURCES " in
    *' src/platform/android/tiny_png.c '*) LDFLAGS="$LDFLAGS -lz" ;;
esac

# Scalar data, SQLite and storage transaction journals use SQLite.
# Other hosts leave scalar data unavailable instead of linking an unused store.
SQLITE_SOURCE=
NEEDS_SQLITE=0
if [ "$RUNNER" = 1 ] || grep -q '^#define ZIRAN_APP_SCALAR_DATA 1$' "$BUILD/services.h"; then
    NEEDS_SQLITE=1
    SOURCES="$SOURCES src/platform/posix/data.c"
else
    CFLAGS="$CFLAGS -DZIRAN_NO_SCALAR_DATA"
fi
if grep -Eq 'zx_sqlite_register|zx_storage_prepare' "$BUILD/services.h"; then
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
    SQLITE_SOURCE=$SQLITE/sqlite3.c
fi
# Gradle's manifest merger still needs permission removal markers.
MERGER=$EDITION
if [ "$USES_MAVEN" = 1 ]; then MERGER=gplay; fi
if [ -n "${ZIRAN_ANDROID_NAMESPACE:-}" ] || [ "$MIN_SDK" -gt 21 ] || [ -s "$BUILD/services.permissions" ] || [ -s "$BUILD/services.providers" ] || [ -s "$BUILD/services.receivers" ] || grep -q 'schemas.android.com/tools' "$MANIFEST"; then
    python3 android/permissions.py "$MANIFEST" "$BUILD/services.permissions" "$BUILD/AndroidManifest.xml" "$MERGER" "$MIN_SDK" "$BUILD/services.providers" "${ZIRAN_ANDROID_PACKAGE:-}" "$BUILD/services.receivers" "${ZIRAN_ANDROID_NAMESPACE:-}"
    MANIFEST=$BUILD/AndroidManifest.xml
fi

if [ -n "${ZIRAN_ANDROID_ZX_RECEIVERS:-}${ZIRAN_ANDROID_ZX_APPLICATION:-}${ZIRAN_ANDROID_ZX_SERVICES:-}${ZIRAN_ANDROID_ZX_ACTIVITIES:-}${ZIRAN_ANDROID_ZX_JOBS:-}" ]; then
    test "$RUNNER" = 0 || { echo 'ZX components require a packaged image' >&2; exit 1; }
    python3 android/receivers.py "$COMPILER_BUILD/ziran-compile" "$IMAGE" "$MANIFEST" \
        "$BUILD" "${ZIRAN_ANDROID_ZX_RECEIVERS:-}" "${ZIRAN_ANDROID_ZX_APPLICATION:-}" \
        "${ZIRAN_ANDROID_ZX_SERVICES:-}" "${ZIRAN_ANDROID_ZX_ACTIVITIES:-}" \
        "${ZIRAN_ANDROID_ZX_JOBS:-}"
fi

# Only the launching project contributes a launcher icon. Embedded projects
# keep their original artwork out of both the APK and the runtime image.
if [ -z "$RES" ] && grep -Fq 'android:icon="@drawable/icon"' "$MANIFEST"; then
    RES=$BUILD/launcher-res
    icon=$PROJECT/assets/icon.png
    if [ "$RUNNER" = 1 ]; then icon=zx-runner/logo-capybara.png; fi
    sh ./ziran icons "$icon" -o "$RES"
fi
rm -rf "$BUILD/start-res"
if [ "$RUNNER" != 1 ]; then
    start_window=$(python3 android/start_window.py "$MANIFEST" "$BUILD/StartManifest.xml" "$BUILD/start-res")
    if [ "$start_window" = own ]; then
        MANIFEST=$BUILD/StartManifest.xml
        if [ -n "$RES" ]; then cp -R "$RES/." "$BUILD/start-res/"; fi
        RES=$BUILD/start-res
    fi
fi

# Native objects compile in parallel and are reused across builds. The key
# covers the compiler, every option and the preprocessed source (the input
# itself for LLVM IR), with this build's temporary folder replaced by the
# fixed name its prefix map records, so any changed header rebuilds.
# Share one resource budget across ABI compilation and ThinLTO backends.
JOBS=$(python3 tools/compiler-cache.py --jobs)
if [ -n "${ZIRAN_ANDROID_JOBS:-}" ]; then
    android_jobs=$(ZIRAN_BUILD_JOBS=$ZIRAN_ANDROID_JOBS python3 tools/compiler-cache.py --jobs)
    if [ "$android_jobs" -lt "$JOBS" ]; then JOBS=$android_jobs; fi
fi
# Like Linux native objects, SDK/module objects belong to the SDK cache so
# independent apps can reuse the same content-addressed compilation.
sdk_key=$(printf '%s' "$ZIRAN_ROOT" | sha256sum)
OBJECT_CACHE=$CACHE_HOME/ziran/projects/${sdk_key%% *}/compiler/android
mkdir -p "$OBJECT_CACHE"
toolchain_id=$(sha256sum "$TOOLCHAIN/clang")
compiler_identity() {
    printf '%s\n' "$toolchain_id"
    sha256sum "$TOOLCHAIN/$1"
    "$TOOLCHAIN/$1" --version
}
object_hash() {
    source=$1
    shift
    # Shell pipelines report only their final command's status. Materialize
    # preprocessing first so a missing/invalid header can never become a cache
    # hit on a truncated input hash.
    case "$source" in
        *.ll) hash_input=$source ;;
        *)
            hash_input=$target.input
            if ! "$@" -E "$source" -o "$hash_input"; then
                rm -f "$hash_input"
                return 1
            fi
            ;;
    esac
    key_status=0
    python3 "$ZIRAN_ROOT/tools/android-object-key.py" "$source" "$hash_input" \
        "$compiler_id" "$BUILD" "$PROJECT" "${SQLITE:-}" "${PROJECT_CACHE:-}" \
        "${CRYPTO_PREFIX:-}" "$@" || key_status=$?
    if [ "$hash_input" != "$source" ]; then rm -f "$hash_input" || return 1; fi
    return "$key_status"
}
compile_object() (
    target=$1
    source=$2
    shift 2
    key=$(object_hash "$source" "$@") || return 1
    cached=$OBJECT_CACHE/${key%% *}.o
    exec 9>"$cached.lock"
    flock 9 || return 1
    if cp "$cached" "$target" 2>/dev/null; then
        touch -c "$cached"
        if [ "${ZIRAN_BUILD_TIMINGS:-0}" = 1 ]; then
            printf 'reused\t%s\n' "$source" >"$target.timing"
        fi
        return 0
    fi
    "$@" -c "$source" -o "$target" || return 1
    staged=$(mktemp "$cached.XXXXXXXX") || return 1
    if ! cp "$target" "$staged" || ! mv "$staged" "$cached"; then
        rm -f "$staged"
        return 1
    fi
    if [ "${ZIRAN_BUILD_TIMINGS:-0}" = 1 ]; then
        printf 'compiled\t%s\n' "$source" >"$target.timing"
    fi
)
# Each job takes a token from the pool and returns it when it ends.
start_object() {
    read -r _ <&3
    (
        cd "$1"
        shift
        if ! compile_object "$@"; then
            : >"$1.failed"
        fi
        echo >&3
    ) &
}
finish_objects() {
    wait
    for failed in "$out"/*.failed; do
        [ -e "$failed" ] || continue
        echo "native compilation failed for $abi" >&2
        exit 1
    done
}

# Prefix maps cover headers and __FILE__, but ThinLTO also hashes LLVM's
# source_filename. Give Clang a relative input from each source tree and
# give the linker stable object names in the original source order. Cached
# dependency roots such as SQLite and OpenSSL live outside the source trees,
# so their headers are remapped before debug metadata records them.
compile_source() {
    source=$1
    shift
    case "$source" in
        "$BUILD"/*) root=$BUILD ;;
        "$SQLITE"/*) root=$SQLITE ;;
        "$NDK"/*) root=$NDK ;;
        "$ZIRAN_ROOT"/*) root=$ZIRAN_ROOT ;;
        "$PROJECT"/*) root=$PROJECT ;;
        /*) # Independently linked service outside the project and SDK
            root=${source%/*}
            set -- "$@" "-ffile-prefix-map=$root=."
            ;;
        *) root=$ZIRAN_ROOT ;;
    esac
    if [ -n "$CRYPTO_PREFIX" ]; then
        set -- "$@" "-ffile-prefix-map=$CRYPTO_PREFIX=/ziran-android-openssl"
    fi
    if [ "$source" = src/platform/android/zx_host.c ] &&
       [ "${ZIRAN_ANDROID_STARTUP_TIMING:-0}" = 1 ]; then
        set -- "$@" -DZIRAN_ANDROID_STARTUP_TIMING=1
    fi
    case "$source" in
        src/platform/android/gpu.c|src/platform/android/zx_host.c|src/platform/posix/data.c|src/zx/ui/host.c|src/platform/gpu/renderer.c|modules/three/android.c|modules/three/model.c|"$ZIRAN_ROOT"/modules/three/model.c)
            if [ "${ZIRAN_ANDROID_FRAME_TIMING:-0}" = 1 ]; then
                set -- "$@" -DZIRAN_ANDROID_FRAME_TIMING=1
            fi
            ;;
    esac
    case "$source" in
        src/platform/android/gpu.c|src/platform/android/zx_host.c)
            if [ "${ZIRAN_ANDROID_INPUT_TIMING:-0}" = 1 ]; then
                set -- "$@" -DZIRAN_ANDROID_INPUT_TIMING=1
            fi
            ;;
    esac
    # NDK tracing starts at API 23. Guard the Three host’s weak imports on API 21.
    if [ "$source" = modules/three/android.c ]; then
        set -- "$@" -D__ANDROID_UNAVAILABLE_SYMBOLS_ARE_WEAK__ -Werror=unguarded-availability
    fi
    # Only entry hosts prepare the app's selected services. Injecting their
    # generated prelude into every SDK/module unit couples otherwise immutable
    # objects to unrelated apps and service-list changes.
    case "$source" in
        src/platform/android/zx_host.c|src/zx/main.c|src/zx/compiled_main.c|*/love/window_android.c)
            set -- "$@" -include "$BUILD/services.h"
            ;;
    esac
    # NativeActivity's implementation comes from NDK glue; keep its export
    # declaration on that unit rather than every module and the SQLite TU.
    if [ -n "$GLUE" ] && [ "$source" = "$GLUE" ]; then
        set -- "$@" -include "$BUILD/android-exports.h"
    fi
    object_count=$((object_count + 1))
    objects="$objects $object_count.o"
    case "$source" in "$BUILD/"*.ll)
        # One process looks up all generated units. Only missing ones need a job.
        if [ "$object_count" = 1 ]; then
            python3 "$ZIRAN_ROOT/tools/android-object-key.py" --reuse "$OBJECT_CACHE" "$out" \
                "$BUILD/units.list" "$compiler_id" "$BUILD" "$PROJECT" "${SQLITE:-}" \
                "${PROJECT_CACHE:-}" "${CRYPTO_PREFIX:-}" \
                "$TOOLCHAIN/$cc" $LTO_FLAGS -Wno-override-module "$@"
        fi
        if [ -e "$out/$object_count.reused" ]; then return; fi
        start_object "$ZIRAN_ROOT" "$out/$object_count.o" "$source" \
            "$TOOLCHAIN/$cc" $LTO_FLAGS -Wno-override-module "$@"
        return
        ;;
    esac
    start_object "$root" "$out/$object_count.o" "${source#"$root"/}" \
        "$TOOLCHAIN/$cc" $CFLAGS -ffile-compilation-dir=. \
        "-ffile-prefix-map=$ZIRAN_ROOT=." "-ffile-prefix-map=$PROJECT=/ziran-android-project" \
        "-ffile-prefix-map=$BUILD=/ziran-android-build" "-ffile-prefix-map=$SQLITE=/ziran-android-sqlite" \
        "-ffile-prefix-map=$NDK=/ziran-android-ndk" \
        -I"$ZIRAN_ROOT/src" -I"$NDK/sources/android/native_app_glue" -I"$ZIRAN_ROOT/modules/host" \
        ${SQLITE_SOURCE:+-I"$SQLITE"} "$@"
}

ABIS=${ZIRAN_ANDROID_ABIS:-armeabi-v7a arm64-v8a}
# Validate before starting any work. Duplicate ABIs would write the same files.
seen=
abi_count=0
for abi in $ABIS; do
    case "$abi" in
        armeabi-v7a|arm64-v8a|x86|x86_64) ;;
        *) echo "unsupported Android ABI: $abi" >&2; exit 1 ;;
    esac
    case " $seen " in
        *" $abi "*) echo "duplicate Android ABI: $abi" >&2; exit 1 ;;
    esac
    if [ "$abi_count" -eq 0 ]; then first_abi=$abi; fi
    seen="$seen $abi"
    abi_count=$((abi_count + 1))
done
[ "$abi_count" -gt 0 ] || { echo 'no Android ABIs selected' >&2; exit 1; }
abi_workers=$abi_count
if [ "$abi_workers" -gt "$JOBS" ]; then abi_workers=$JOBS; fi
abi_jobs=$((JOBS / abi_workers))
abi_extra=$((JOBS % abi_workers))
echo "native budget: jobs=$JOBS concurrent-abis=$abi_workers jobs-per-abi=$abi_jobs extra-jobs=$abi_extra"
# Build the shared host tool once before ABI workers start.
make -s "$COMPILER_BUILD/ziran-android-crypto"
build_abi() (
    abi=$1
    abi_jobs=$2
    export ZIRAN_BUILD_JOBS=$abi_jobs
    abi_started=$(date +%s%N)
    case $abi in
        armeabi-v7a) cc=armv7a-linux-androideabi21-clang ;;
        arm64-v8a) cc=aarch64-linux-android21-clang ;;
        x86) cc=i686-linux-android21-clang ;;
        x86_64) cc=x86_64-linux-android21-clang ;;
        *) echo "unsupported Android ABI: $abi" >&2; exit 1 ;;
    esac
    if [ -n "$GUEST_LLVM" ]; then
        case "$abi" in
            armeabi-v7a) cc=armv7a-linux-androideabi28-clang ;;
            arm64-v8a) cc=aarch64-linux-android28-clang ;;
            *) echo "No on-device guest LLVM support for $abi" >&2; exit 1 ;;
        esac
    fi
    out=$BUILD/libs/$abi
    mkdir -p "$out"
    echo "building $abi"
    if [ -n "$GUEST_LLVM" ]; then
        guest_root=$GUEST_LLVM/$abi
        if [ ! -f "$guest_root/lib/libLLVM.so" ]; then
            echo "Missing $abi guest compiler bundle. Run scripts/guest-llvm-android.py with --abi $abi" >&2
            exit 1
        fi
        mkdir -p "$BUILD/assets/guest-llvm/$abi"
        cp -R "$guest_root/licenses/." "$BUILD/assets/guest-llvm/$abi/"
        cp "$guest_root"/lib/*.so "$out/"
        "$TOOLCHAIN/$cc" -O2 -std=gnu11 -shared -fPIC -fvisibility=hidden \
            -DZIRAN_GUEST_LLVM -I"$guest_root/include" -Isrc -Wl,--no-undefined \
            -Wl,-soname,libzxguest.so -Wl,-z,max-page-size=16384 -L"$out" \
            src/zx/guest_llvm.c -lLLVM -o "$out/libzxguest.so"
    fi
    size_flags=
    compile_flags=
    if [ "$COMPRESSION" = maximum ] && [ "$OPTIMIZATION" != -O2 ]; then
        size_flags=-Wl,--icf=safe
        # Outlining repeated ARM64 sequences replaces compressible instructions
        # with calls at different offsets. Optimize the size inside the APK.
        if [ "$abi" = arm64-v8a ] && [ "$OPTIMIZATION" = -Oz ]; then
            size_flags="$size_flags -Wl,-mllvm,-enable-machine-outliner=never"
        fi
        # Sharing heap checks shrinks ARM64 code but costs space with Thumb-2.
        if [ "$abi" = arm64-v8a ] && [ "$EXECUTION" = aot ]; then
            compile_flags=-DZIRAN_COMPACT_NATIVE
        fi
        # ARMv7 supports Thumb-2 throughout the Android ABI. Keep the ISA
        # selection local to this target in a multi-ABI build.
        if [ "$abi" = armeabi-v7a ]; then
            compile_flags=-mthumb
            size_flags="$size_flags -mthumb"
        fi
    fi
    PACKAGE_FLAGS=
    LIBRARY_FLAGS=
    PNG_FLAGS=
    if [ "$USES_AVIF" = 1 ]; then
        avif=$(ZIRAN_BUILD_JOBS="$abi_jobs" sh android/avif.sh "$abi" "$NDK")
        compile_flags="$compile_flags -DZIRAN_ANDROID_AVIF -I$avif/include"
        LIBRARY_FLAGS="$LIBRARY_FLAGS $avif/lib/libavif.a $avif/lib/libdav1d.a"
        if [ "$abi" = "$first_abi" ]; then
            mkdir -p "$BUILD/assets/licenses"
            cp "$avif/licenses.txt" "$BUILD/assets/licenses/avif.txt"
        fi
    fi
    if [ "$USES_THREE" = 1 ]; then
        png=$(sh android/png.sh "$abi" "$NDK")
        compile_flags="$compile_flags -I$png/include"
        PNG_FLAGS="$png/libpng.a -lz"
    fi
    CRYPTO_PREFIX=$("$COMPILER_BUILD/ziran-android-crypto" "$abi" "$NDK" \
        "$BUILD/services.sources" "$BUILD/services.packages")
    packages=$BUILD/services.packages
    if grep -Fxq libheif "$packages"; then
        # A shared decoder stays replaceable and does not pull desktop codecs
        # or a second copy of the C++ runtime into the host's static link.
        heif=$(ZIRAN_BUILD_JOBS="$abi_jobs" sh android/heif.sh "$abi" "$NDK")
        cp "$heif/lib/libziran_heif.so" "$out/"
        if [ "$abi" = "$first_abi" ]; then
            mkdir -p "$BUILD/assets/licenses/heif"
            cp "$heif/licenses/"*.txt "$BUILD/assets/licenses/heif/"
        fi
        compile_flags="$compile_flags -I$heif/include"
        LIBRARY_FLAGS="$LIBRARY_FLAGS -L$heif/lib -lziran_heif"
        sed '/^libheif$/d' "$packages" >"$out/packages"
        packages=$out/packages
    fi
    PACKAGE_FLAGS=$(sh android/packages.sh "$abi" "$packages" "$CRYPTO_PREFIX")
    # NDK system libraries come from the sysroot of the minimum API level.
    case $abi in
        armeabi-v7a) triple=arm-linux-androideabi ;;
        arm64-v8a) triple=aarch64-linux-android ;;
        x86) triple=i686-linux-android ;;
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
    set -- $compile_flags
    while IFS= read -r directory; do
        case "$directory" in /*) ;; *) directory=$ZIRAN_ROOT/$directory ;; esac
        set -- "$@" -iquote "$directory"
    done <"$BUILD/services.includes"
    # packages.sh returns both pkg-config cflags and libraries.
    for flag in $PACKAGE_FLAGS; do
        case "$flag" in
            -L*|-l*|-Wl,*|*.a|*.so) ;;
            *) set -- "$@" "$flag" ;;
        esac
    done
    object_count=0
    objects=
    compiler_id=$(compiler_identity "$cc")
    objects_started=$(date +%s%N)
    rm -f "$out/jobs" "$out"/*.reused
    mkfifo "$out/jobs"
    exec 3<>"$out/jobs"
    job=0
    while [ "$job" -lt "$abi_jobs" ]; do
        echo >&3
        job=$((job + 1))
    done
    if [ "$EXECUTION" = runner ]; then
        compile_source "$APP_SOURCE" "$@"
    else
        while IFS= read -r unit; do
            compile_source "$BUILD/$unit" "$@"
        done <"$BUILD/units.list"
    fi
    for source in $SOURCES; do
        compile_source "$source" "$@"
    done
    while IFS= read -r source; do
        compile_source "$source" "$@"
    done <"$BUILD/services.sources"
    if [ -n "$SQLITE_SOURCE" ]; then
        compile_source "$SQLITE_SOURCE" -include "$ZIRAN_ROOT/android/sqlite_config.h"
    fi
    if [ -n "$GLUE" ]; then
        compile_source "$GLUE" "$@"
    fi
    finish_objects
    exec 3>&-
    objects_finished=$(date +%s%N)
    # Keep optimized ThinLTO objects across builds; LLVM keys them by inputs
    # and compiler options, so changed sources still rebuild normally.
    lto_cache=$PROJECT_CACHE/thinlto/$abi
    mkdir -p "$lto_cache"
    (
        cd "$out"
        "$TOOLCHAIN/$cc" $LTO_FLAGS $size_flags $LDFLAGS -shared -Wl,-soname,libziran.so \
            -Wl,--build-id=sha1,--gc-sections,--exclude-libs,ALL,--threads="$abi_jobs",--thinlto-jobs="$abi_jobs" \
            -Wl,--thinlto-cache-dir="$lto_cache" \
            -Wl,--thinlto-cache-policy=cache_size_bytes=512m:prune_after=168h \
            -Wl,--version-script="$BUILD/android-exports.map" \
            -o libziran.so $objects $PACKAGE_FLAGS $LIBRARY_FLAGS $PNG_FLAGS -landroid -llog -lm
    )
    mkdir -p "$BUILD/symbols/$abi"
    "$TOOLCHAIN/llvm-objcopy" --only-keep-debug \
        "$out/libziran.so" "$BUILD/symbols/$abi/libziran.so"
    "$TOOLCHAIN/llvm-strip" --strip-unneeded "$out/libziran.so"
    python3 "$ZIRAN_ROOT/android/build-id.py" "$out/libziran.so" "$BUILD/symbols/$abi/libziran.so"
    if [ "${ZIRAN_BUILD_TIMINGS:-0}" = 1 ]; then
        python3 - "$abi" "$out" "$abi_jobs" "$abi_started" "$objects_started" \
            "$objects_finished" "$(date +%s%N)" <<'PY'
import json
from pathlib import Path
import sys
abi, out, jobs, started, objects_started, objects_finished, finished = sys.argv[1:]
records = [path.read_text().split('\t', 1) for path in Path(out).glob('*.timing')]
print('android-native: ' + json.dumps({
    'abi': abi, 'jobs': int(jobs), 'units': len(records),
    'compiled': sum(record[0] == 'compiled' for record in records),
    'reused': sum(record[0] == 'reused' for record in records),
    'dependencies_seconds': (int(objects_started) - int(started)) / 1e9,
    'objects_seconds': (int(objects_finished) - int(objects_started)) / 1e9,
    'link_and_symbols_seconds': (int(finished) - int(objects_finished)) / 1e9,
}), file=sys.stderr)
PY
    fi
)
# Wait for every ABI even after an error, so packaging cannot race native work.
abi_pids=
wait_abis() {
    abi_status=0
    for abi_pid in $abi_pids; do
        if wait "$abi_pid"; then :; else abi_status=1; fi
    done
    abi_pids=
    [ "$abi_status" = 0 ]
}
active_abis=0
for abi in $ABIS; do
    worker_jobs=$abi_jobs
    if [ "$active_abis" -lt "$abi_extra" ]; then worker_jobs=$((worker_jobs + 1)); fi
    build_abi "$abi" "$worker_jobs" &
    abi_pids="$abi_pids $!"
    active_abis=$((active_abis + 1))
    if [ "$active_abis" -eq "$abi_workers" ]; then
        wait_abis
        active_abis=0
    fi
done
wait_abis
rm -f "$SYMBOLS"
(cd "$BUILD/symbols" && zip -q -r "$SYMBOLS" .)

rm -rf "$BUILD/apk"
for abi in $ABIS; do
    mkdir -p "$BUILD/apk/lib/$abi"
    cp "$BUILD/libs/$abi/"*.so "$BUILD/apk/lib/$abi/"
done
if [ "$EDITION" = gplay ] || [ "$USES_MAVEN" = 1 ]; then
    package=$(sh android/gplay.sh "$BUILD" "$SDK" "$MANIFEST" "$RES" \
        "$TARGET_SDK" "$VERSION_CODE" "$VERSION_NAME" "$SIGNING" "$OUTPUT" "${ZIRAN_ANDROID_PACKAGE:-}" "$BUNDLE" "$MIN_SDK")
    if [ -f "$BUILD/resources.ids" ] && [ -z "$BUNDLE" ]; then
        python3 android/resource_ids.py "$BT/aapt2" "$OUTPUT" "$BUILD/resources.ids"
    fi
    echo "built $OUTPUT"
    install_apk "$package"
    exit 0
fi
if [ "$COMPRESSION" = maximum ] && [ "$RUNNER" != 1 ]; then
    mkdir -p "$BUILD/apk/assets"
    mv "$BUILD/assets/app.zx" "$BUILD/apk/assets/app.zx"
    # Keep embedded model meshes in the same maximum Deflate pass as the image.
    python3 - "$BUILD" <<'PYMODELS'
from pathlib import Path
import sys

root = Path(sys.argv[1])
for model in (root / 'assets').rglob('*.vrm'):
    if model.is_file():
        target = root / 'apk' / model.relative_to(root)
        target.parent.mkdir(parents=True, exist_ok=True)
        model.rename(target)
PYMODELS
fi

"$BT/aapt2" compile --dir android/res -o "$BUILD/zx-resources.zip"
set -- "$BUILD/zx-resources.zip"
if [ -n "$RES" ]; then
    "$BT/aapt2" compile --dir "$RES" -o "$BUILD/resources.zip"
    set -- "$@" "$BUILD/resources.zip"
fi

if [ -f "$BUILD/resources.ids" ]; then set -- "$@" --stable-ids "$BUILD/resources.ids"; fi
# The runtime reads the image in place. Compressed, it would have to unpack it first.
"$BT/aapt2" link -o $BUILD/ziran-unsigned.apk -0 .zx \
    -I "$JAR" \
    --manifest "$MANIFEST" \
    "$@" \
    -A "$BUILD/assets" \
    --min-sdk-version "$MIN_SDK" --target-sdk-version "$TARGET_SDK" \
    --version-code "$VERSION_CODE" --version-name "$VERSION_NAME" \
    ${ZIRAN_ANDROID_PACKAGE:+--rename-manifest-package "$ZIRAN_ANDROID_PACKAGE"}

if [ -f "$BUILD/resources.ids" ]; then
    python3 android/resource_ids.py "$BT/aapt2" "$BUILD/ziran-unsigned.apk" "$BUILD/resources.ids"
fi

rm -rf "$BUILD/classes" "$BUILD/dex"
mkdir -p "$BUILD/classes" "$BUILD/dex"
set --
if [ "$ACTIVITY" != com.ziran.app.LoveActivity ]; then
    # A custom manifest can declare the LÖVE host independently of the native host.
    "$BT/aapt2" dump xmltree --file AndroidManifest.xml "$BUILD/ziran-unsigned.apk" \
        >"$BUILD/manifest-tree"
    if ! grep -Fq LoveActivity "$BUILD/manifest-tree"; then
        set -- ! -path android/java/com/ziran/app/LoveActivity.java
    fi
fi
find -L android/java -type f -name '*.java' "$@" >"$BUILD/java-sources"
if [ "${ZIRAN_ANDROID_INPUT_TIMING:-0}" = 1 ]; then
    # A compile-time constant removes the whole Activity timing branch in
    # ordinary builds. Generate only the explicitly instrumented variant.
    sed 's/ENABLED = false/ENABLED = true/' \
        android/java/com/ziran/app/InputTiming.java >"$BUILD/InputTiming.java"
    sed '\|^android/java/com/ziran/app/InputTiming.java$|d' \
        "$BUILD/java-sources" >"$BUILD/java-sources-input-timing"
    mv "$BUILD/java-sources-input-timing" "$BUILD/java-sources"
    echo "$BUILD/InputTiming.java" >>"$BUILD/java-sources"
fi
if [ "$RUNNER" = 1 ]; then
    echo zx-runner/android/RunnerActivity.java >>"$BUILD/java-sources"
fi
sed '/^$/d' "$BUILD/services.java" >>"$BUILD/java-sources"
# Most edits leave the Java sources alone. The key covers their contents, both
# compilers, the Android API and the options.
java_key=$({
    echo "android-dex-1 $MIN_SDK"
    javac -version 2>&1
    sha256sum "$JAR" "$BT/lib/d8.jar" | cut -c1-64
    if [ -n "$ZXING_JAR" ]; then sha256sum <"$ZXING_JAR"; fi
    LC_ALL=C sort "$BUILD/java-sources" | while IFS= read -r source; do
        printf '%s ' "${source##*/}"
        sha256sum <"$source"
    done
} | sha256sum)
java_cached=$OBJECT_CACHE/${java_key%% *}.dex
if ! cp "$java_cached" "$BUILD/dex/classes.dex" 2>/dev/null; then
    set --
    if [ -n "$ZXING_JAR" ]; then set -- "$ZXING_JAR"; fi
    javac -classpath "$JAR${ZXING_JAR:+:$ZXING_JAR}" -d "$BUILD/classes" @"$BUILD/java-sources"
    "$BT/d8" --release --min-api "$MIN_SDK" --lib "$JAR" \
        --output $BUILD/dex "$@" $(find $BUILD/classes -type f -name '*.class')
    java_staged=$(mktemp "$java_cached.XXXXXXXX")
    cp "$BUILD/dex/classes.dex" "$java_staged"
    mv "$java_staged" "$java_cached"
fi

if [ "$EDITION" = fdroid ]; then
    # ZIP stores local DOS timestamps. Normalize only staged build outputs.
    export TZ=UTC
    find "$BUILD/apk" -type f -exec touch -t 198001010000 {} +
    touch -t 198001010000 "$BUILD/dex/classes.dex"
fi
if [ "$COMPRESSION" = maximum ]; then
    cp -p "$BUILD/dex/classes.dex" "$BUILD/apk/classes.dex"
    # apksigner drops directory entries. Their removal moves stored resources
    # and changes the ZIP padding that F-Droid must reproduce. Pack only files.
    set -- classes.dex
    for abi in $ABIS; do
        for shared in "$BUILD/apk/lib/$abi/"*.so; do
            set -- "$@" "lib/$abi/${shared##*/}"
        done
    done
    if [ "$RUNNER" != 1 ]; then
        set -- assets/app.zx '-ir!*.vrm' "$@"
    fi
    (cd "$BUILD/apk" && "$ZIP_MAX" a -tzip -mm=Deflate -mx=9 -mmt=1 -bso0 \
        ../ziran-unsigned.apk "$@")
else
    (cd "$BUILD/dex" && zip -q -9 ../ziran-unsigned.apk classes.dex)
    (cd "$BUILD/apk" && zip -q -9 -D -r ../ziran-unsigned.apk lib)
fi

if [ "$EDITION" = fdroid ]; then
    sh android/align-fdroid.sh "$BUILD/ziran-unsigned.apk" "$BUILD/ziran-aligned.apk" "$PROJECT_CACHE/dependencies"
    "$BT/zipalign" -c -P 16 4 "$BUILD/ziran-aligned.apk"
    # Both offline editions have the same manifest and payload. Apply the
    # standard alignment separately to the original, unaligned archive.
    if [ "$SIGNING" = unsigned ] && [ -n "${ZIRAN_ANDROID_STANDARD_APK:-}" ]; then
        "$BT/zipalign" -f 4 "$BUILD/ziran-unsigned.apk" "$ZIRAN_ANDROID_STANDARD_APK"
    fi
else
    "$BT/zipalign" -f 4 "$BUILD/ziran-unsigned.apk" "$BUILD/ziran-aligned.apk"
fi

if [ "$SIGNING" = unsigned ]; then
    cp "$BUILD/ziran-aligned.apk" "$APK"
    echo "built unsigned $APK"
    exit 0
fi

KS=$HOME/.android/debug.keystore
if [ ! -f "$KS" ]; then
    mkdir -p "$HOME/.android"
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
echo "built $APK"

install_apk "${ZIRAN_ANDROID_PACKAGE:-${ZIRAN_ANDROID_NAMESPACE:-org.ziranlang.app}}"
