#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

# Builds the pinned liboqs (0.16.0) static library for the Android ABIs into
# the Android dependency root, whose pkg-config metadata android/packages.sh
# resolves for links. Same pinned archive, digest and minimal configuration
# as the native prefix build.
commit=3ad27a398f00c7066585aca4c5d2f210991f119b
digest=70ab2c8a4f422d294e5ac0e8476923757f5a1c1ab18783d3985a86e55f6daabe
root=$PWD
cache=$root/build/dependencies/liboqs-$commit
archive=$cache/liboqs-$commit.tar.gz
source=$cache/source
deps=${ZIRAN_ANDROID_DEPS:-$root/build/android-deps}
case "$deps" in /*) ;; *) deps=$root/$deps ;; esac
sdk=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-$HOME/Android/Sdk}}
ndk=${ANDROID_NDK_HOME:-$(ls -d "$sdk"/ndk/* 2>/dev/null | sort -V | tail -1)}
toolchain=$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin
test -d "$toolchain" || { echo "Android NDK not found under $sdk/ndk" >&2; exit 1; }

mkdir -p "$cache"
if [ ! -f "$archive" ]; then
    curl -fsSL -o "$archive.download" \
        "https://github.com/open-quantum-safe/liboqs/archive/$commit.tar.gz"
    mv "$archive.download" "$archive"
fi
printf '%s  %s\n' "$digest" "$archive" | sha256sum -c -
if [ ! -f "$source/CMakeLists.txt" ]; then
    mkdir -p "$source"
    tar -xzf "$archive" --strip-components=1 -C "$source"
fi

for abi in ${ZIRAN_ANDROID_ABIS:-armeabi-v7a arm64-v8a}; do
    case "$abi" in
        armeabi-v7a|arm64-v8a) ;;
        *) echo "unsupported Android ABI: $abi" >&2; exit 1 ;;
    esac
    cmake -S "$source" -B "$cache/$abi" \
        -DCMAKE_SYSTEM_NAME=Android -DCMAKE_ANDROID_NDK="$ndk" \
        -DCMAKE_ANDROID_ARCH_ABI="$abi" -DCMAKE_ANDROID_API=21 \
        -DCMAKE_BUILD_TYPE=MinSizeRel -DBUILD_SHARED_LIBS=OFF \
        -DOQS_BUILD_ONLY_LIB=ON -DOQS_USE_OPENSSL=OFF -DOQS_DIST_BUILD=OFF \
        -DOQS_OPT_TARGET=generic '-DOQS_MINIMAL_BUILD=SIG_ml_dsa_44;KEM_ml_kem_768' \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        -DCMAKE_INSTALL_PREFIX="$deps/$abi" -DCMAKE_INSTALL_LIBDIR=lib
    cmake --build "$cache/$abi" --target oqs -j2
    cmake --install "$cache/$abi"
done
