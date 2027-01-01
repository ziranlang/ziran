#!/bin/sh
set -eu
abi=$1
ndk=$2
version=1.6.58
digest=177d81fd1ba1a46ff64da7f24260814876bd0a27ee5bed6dc9dbdd1fe28f3a67cb6f11c74a68f8380a9a7ab0d95c0022b847b1a3e4d939f2a562274627205789
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
. "$root/tools/kept.sh"
recipe=$(sha256sum < "$0")
toolchain=$(sha256sum "$ndk/source.properties" "$ndk/build/cmake/android.toolchain.cmake" \
    "$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/clang")
key=$(printf '%s\n' "$recipe" "$ndk" "$toolchain" "$abi" | sha256sum)
output=$tools/android/$abi/png
(
    keep_in "$tools/android/$abi"
    if is_kept png "$key"; then exit 0; fi
    start_work
    archive=$work/libpng.tar.gz
    fetch "https://storage.googleapis.com/webassembly/emscripten-ports/libpng-$version.tar.gz" "$archive" "$digest"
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
    keep "$work/output" png "$key"
) >&2
printf '%s\n' "$output"
