#!/bin/sh
set -eu

compiler=$(realpath "$(command -v "$1")")
toolchain=$(dirname "$compiler")
longjmp=$2
case "$longjmp" in
    wasm) exceptions=-fwasm-exceptions ;;
    emscripten) exceptions= ;;
    *) exit 2 ;;
esac

. "$(dirname "$0")/../avif-sources.sh"
recipe=$(cat "$0" "$(dirname "$0")/../avif-sources.sh" | sha256sum)
version=$("$compiler" --version)
key=$(printf '%s\n' "$recipe" "$compiler" "$version" "$longjmp" | sha256sum)
output=$cache/avif-${key%% *}

(
    flock 9
    if [ -f "$output/lib/libavif.a" ] && [ -f "$output/lib/libdav1d.a" ]; then
        exit 0
    fi
    work=$(mktemp -d "$cache/build.XXXXXXXX")
    trap 'rm -rf "$work"' EXIT
    trap 'exit 1' HUP INT TERM
    extract_source videolan/dav1d "$dav1d_commit" "$dav1d_digest"
    extract_source AOMediaCodec/libavif "$avif_commit" "$avif_digest"
    prefix=$work/output
    export EMCC_CORES=${EMCC_CORES:-2}
    export PATH="$toolchain:$PATH"
    unset PKG_CONFIG_PATH PKG_CONFIG_SYSROOT_DIR
    export PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig"
    cat > "$work/wasm.ini" <<EOF_INI
[binaries]
c = '$compiler'
ar = '$toolchain/emar'
ranlib = '$toolchain/emranlib'

[host_machine]
system = 'emscripten'
cpu_family = 'wasm32'
cpu = 'wasm32'
endian = 'little'

[properties]
needs_exe_wrapper = true

[built-in options]
c_args = ['-sSUPPORT_LONGJMP=$longjmp'${exceptions:+, '$exceptions'}]
c_link_args = ['-sSUPPORT_LONGJMP=$longjmp'${exceptions:+, '$exceptions'}]
EOF_INI
    meson setup "$work/dav1d-build" "$work/dav1d" --cross-file "$work/wasm.ini" \
        --prefix "$prefix" --libdir lib --wrap-mode nofallback --default-library static \
        --buildtype release -Denable_asm=false -Denable_tests=false -Denable_tools=false
    meson compile -C "$work/dav1d-build" -j 2
    meson install -C "$work/dav1d-build" --no-rebuild
    "$toolchain/emcmake" cmake -G Ninja -S "$work/libavif" -B "$work/avif-build" \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_C_FLAGS="-sSUPPORT_LONGJMP=$longjmp $exceptions" -DBUILD_SHARED_LIBS=OFF \
        -DAVIF_CODEC_DAV1D=SYSTEM -DDAV1D_LIBRARY="$prefix/lib/libdav1d.a" \
        -DDAV1D_INCLUDE_DIR="$prefix/include" -DAVIF_LIBYUV=OFF
    cmake --build "$work/avif-build" -j 2
    cmake --install "$work/avif-build"
    write_licenses
    mv "$prefix" "$output"
) 9>"$cache/lock" >&2
printf '%s\n' "$output"
