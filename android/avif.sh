#!/bin/sh
set -eu
abi=$1
ndk=$2
case "$abi" in
    armeabi-v7a) triple=armv7a-linux-androideabi family=arm cpu=armv7a ;;
    arm64-v8a) triple=aarch64-linux-android family=aarch64 cpu=aarch64 ;;
    x86) triple=i686-linux-android family=x86 cpu=i686 ;;
    x86_64) triple=x86_64-linux-android family=x86_64 cpu=x86_64 ;;
    *) exit 2 ;;
esac
bin=$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
. "$root/tools/kept.sh"
. "$root/tools/avif-sources.sh"
key=$({ cat "$0" "$root/tools/avif-sources.sh" "$ndk/source.properties"; echo "$abi"; } | sha256sum)
output=$tools/android/$abi/avif
(
    keep_in "$tools/android/$abi"
    if is_kept avif "$key"; then exit 0; fi
    start_work
    extract_source videolan/dav1d "$dav1d_commit" "$dav1d_digest"
    extract_source AOMediaCodec/libavif "$avif_commit" "$avif_digest"
    prefix=$work/output
    unset PKG_CONFIG_PATH PKG_CONFIG_SYSROOT_DIR
    export PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig"
    cat > "$work/android.ini" <<END
[binaries]
c = '$bin/${triple}21-clang'
ar = '$bin/llvm-ar'
strip = '$bin/llvm-strip'
ranlib = '$bin/llvm-ranlib'
[host_machine]
system = 'android'
cpu_family = '$family'
cpu = '$cpu'
endian = 'little'
[properties]
needs_exe_wrapper = true
END
    jobs=${ZIRAN_BUILD_JOBS:-2}
    meson setup "$work/dav1d-build" "$work/dav1d" --cross-file "$work/android.ini" \
        --prefix "$prefix" --libdir lib --wrap-mode nofallback --default-library static \
        --buildtype release -Denable_asm=false -Denable_tests=false -Denable_tools=false
    meson compile -C "$work/dav1d-build" -j "$jobs"
    meson install -C "$work/dav1d-build" --no-rebuild
    cmake -G Ninja -S "$work/libavif" -B "$work/avif-build" \
        -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-21 -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib \
        -DBUILD_SHARED_LIBS=OFF -DAVIF_CODEC_DAV1D=SYSTEM -DDAV1D_LIBRARY="$prefix/lib/libdav1d.a" \
        -DDAV1D_INCLUDE_DIR="$prefix/include" -DAVIF_LIBYUV=OFF
    cmake --build "$work/avif-build" -j "$jobs"
    cmake --install "$work/avif-build"
    write_licenses
    keep "$prefix" avif "$key"
) >&2
printf '%s\n' "$output"
