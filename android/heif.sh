#!/bin/sh
# Build the replaceable HEIC decoder for the Android photo provider. No encoders,
# plugin search paths or optional desktop codecs are needed in an APK.
set -eu
abi=$1
ndk=$(realpath "$2")
case $abi in armeabi-v7a|arm64-v8a|x86|x86_64) ;; *) exit 1 ;; esac
cache=${XDG_CACHE_HOME:-$HOME/.cache}/ziran/android-heif
mkdir -p "$cache"
cache=$(realpath "$cache")
toolchain=$ndk/build/cmake/android.toolchain.cmake
key=$(sha256sum "$(realpath "$0")" "$toolchain" "$ndk/source.properties" "$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/clang" | sha256sum | cut -d' ' -f1)
output=$cache/$abi-$key
fetch() {
    name=$1 version=$2 digest=$3
    archive=$name-$version.tar.gz
    (
        flock 8
        if [ ! -f "$cache/$archive" ]; then
            curl -fsSL --retry 2 "https://github.com/strukturag/$name/releases/download/v$version/$archive" -o "$work/$archive"
            printf '%s  %s\n' "$digest" "$work/$archive" | sha256sum -c -
            mv "$work/$archive" "$cache/$archive"
        fi
        printf '%s  %s\n' "$digest" "$cache/$archive" | sha256sum -c -
    ) 8>"$cache/$archive.lock"
    mkdir "$work/$name"
    tar -xzf "$cache/$archive" --strip-components=1 -C "$work/$name"
}
build() {
    project=$1
    shift
    # Keep the random folder out of the debug data, which the build ID covers. The
    # 32-bit ARM decoder has assembly sources besides C++.
    paths="-ffile-prefix-map=$work=/ziran/heif -ffile-prefix-map=$ndk=/ziran/ndk"
    cmake -S "$work/$project" -B "$work/$project-build" \
        -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-21 \
        -DCMAKE_INSTALL_PREFIX="$work/prefix" -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        -DCMAKE_CXX_FLAGS="$paths" -DCMAKE_C_FLAGS="$paths" -DCMAKE_ASM_FLAGS="$paths" \
        -DCMAKE_SHARED_LINKER_FLAGS='-Wl,-z,max-page-size=16384 -Wl,--exclude-libs,ALL' \
        -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=TRUE "$@"
    cmake --build "$work/$project-build" --parallel "${ZIRAN_BUILD_JOBS:-2}"
    cmake --install "$work/$project-build" --strip
}
(
    flock 9
    if [ -f "$output/lib/libziran_heif.so" ]; then exit 0; fi
    work=$(mktemp -d "$cache/heif-XXXXXXXX")
    trap 'rm -rf "$work"' EXIT
    trap 'exit 1' HUP INT TERM
    fetch libde265 1.1.3 554228bd17788c99a7e63b37ab5634722190e6e2bf60c1dcb01cef328e133905
    fetch libheif 1.23.7 f7483e818503ea6224c8863e4a56ac02c7089021a98472c811c12aa19faf2475
    build libde265 -DBUILD_SHARED_LIBS=OFF -DENABLE_DECODER=OFF -DENABLE_SDL=OFF
    # Android 9's framework already links an unrelated libheif.so. Give ours
    # a distinct filename AND SONAME so the two providers can coexist.
    echo 'cmake_language(DEFER CALL set_target_properties heif PROPERTIES OUTPUT_NAME ziran_heif)' >"$work/soname.cmake"
    build libheif -DCMAKE_PROJECT_libheif_INCLUDE="$work/soname.cmake" -DBUILD_SHARED_LIBS=ON -DENABLE_PLUGIN_LOADING=OFF -DWITH_LIBDE265=ON \
        -DLIBDE265_INCLUDE_DIR="$work/prefix/include" -DLIBDE265_LIBRARY="$work/prefix/lib/libde265.a" \
        -DENABLE_PARALLEL_TILE_DECODING=OFF -DBUILD_DOCUMENTATION=OFF -DBUILD_TESTING=OFF \
        -DWITH_X265=OFF -DWITH_X264=OFF -DWITH_OpenH264_DECODER=OFF -DWITH_LIBSHARPYUV=OFF \
        -DWITH_AOM_DECODER=OFF -DWITH_AOM_ENCODER=OFF -DWITH_EXAMPLES=OFF -DWITH_GDK_PIXBUF=OFF
    mkdir -p "$work/prefix/licenses"
    cp "$work/libheif/COPYING" "$work/prefix/licenses/libheif.txt"
    cp "$work/libde265/libde265/COPYING" "$work/prefix/licenses/libde265.txt"
    "$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-readelf" -d "$work/prefix/lib/libziran_heif.so" |
        grep -F 'Library soname: [libziran_heif.so]' >/dev/null
    mv "$work/prefix" "$output"
) 9>"$output.lock" >&2
printf '%s\n' "$output"
