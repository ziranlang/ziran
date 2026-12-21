#!/bin/sh
set -eu
abi=$1
ndk=$2
version=1.6.58
digest=177d81fd1ba1a46ff64da7f24260814876bd0a27ee5bed6dc9dbdd1fe28f3a67cb6f11c74a68f8380a9a7ab0d95c0022b847b1a3e4d939f2a562274627205789
cache=${XDG_CACHE_HOME:-$HOME/.cache}/ziran/android-png
mkdir -p "$cache"
cache=$(realpath "$cache")
recipe=$(sha256sum < "$0")
toolchain=$(sha256sum "$ndk/source.properties" "$ndk/build/cmake/android.toolchain.cmake" \
    "$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/clang")
key=$(printf '%s\n' "$recipe" "$ndk" "$toolchain" "$abi" | sha256sum)
output=$cache/png-$version-$abi-${key%% *}
(
    flock 9
    if [ -f "$output/libpng.a" ] && [ -f "$output/include/png.h" ]; then exit 0; fi
    work=$(mktemp -d "$cache/build.XXXXXXXX")
    trap 'rm -rf "$work"' EXIT
    trap 'exit 1' HUP INT TERM
    archive=$cache/libpng-$version.tar.gz
    (
        flock 8
        if [ ! -f "$archive" ]; then
            curl -fsSL -o "$work/libpng.tar.gz" "https://storage.googleapis.com/webassembly/emscripten-ports/libpng-$version.tar.gz"
            printf '%s  %s\n' "$digest" "$work/libpng.tar.gz" | sha512sum -c -
            mv "$work/libpng.tar.gz" "$archive"
        fi
        printf '%s  %s\n' "$digest" "$archive" | sha512sum -c -
    ) 8>"$cache/lock"
    mkdir -p "$work/source" "$work/output/include"
    tar -xzf "$archive" --strip-components=1 -C "$work/source"
    cmake -S "$work/source" -B "$work/build" \
        -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-21 \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_TESTS=OFF -DPNG_TOOLS=OFF
    cmake --build "$work/build" --parallel "${ZIRAN_BUILD_JOBS:-2}"
    cp "$work/build/libpng16.a" "$work/output/libpng.a"
    cp "$work/source/png.h" "$work/source/pngconf.h" "$work/build/pnglibconf.h" "$work/output/include/"
    rm -rf "$output"
    mv "$work/output" "$output"
) 9>"$cache/${key%% *}.lock" >&2
printf '%s\n' "$output"
