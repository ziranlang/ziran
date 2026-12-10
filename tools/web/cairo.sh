#!/bin/sh
set -eu

compiler=$(realpath "$(command -v "$1")")
toolchain=$(dirname "$compiler")
longjmp=$2
case "$longjmp" in
    wasm) suffix=-legacysjlj; exceptions=-fwasm-exceptions ;;
    emscripten) suffix=; exceptions= ;;
    *) exit 2 ;;
esac

cairo_version=1.18.6
cairo_digest=1c767308174337a74694da0f3ec069c271452163a1ef4540964c50c301f157d4
pixman_version=0.46.4
pixman_digest=a098c33924754ad43f981b740f6d576c70f9ed1006e12221b1845431ebce1239
cache=${XDG_CACHE_HOME:-$HOME/.cache}/ziran/web-cairo
mkdir -p "$cache"
cache=$(realpath "$cache")
sysroot=$("$toolchain/em-config" CACHE)/sysroot
ports=$("$toolchain/em-config" PORTS)
recipe=$(sha256sum < "$0")
version=$("$compiler" --version)
key=$(printf '%s\n' "$recipe" "$compiler" "$version" "$sysroot" "$ports" "$longjmp" | sha256sum)
output=$cache/cairo-$cairo_version-${key%% *}

extract_release() {
    name=$1
    digest=$2
    destination=$3
    archive=$cache/$name.tar.xz
    if [ ! -f "$archive" ]; then
        curl -fsSL -o "$work/$name.tar.xz" "https://cairographics.org/releases/$name.tar.xz"
        printf '%s  %s\n' "$digest" "$work/$name.tar.xz" | sha256sum -c -
        mv "$work/$name.tar.xz" "$archive"
    fi
    printf '%s  %s\n' "$digest" "$archive" | sha256sum -c -
    mkdir -p "$destination"
    tar -xJf "$archive" --strip-components=1 -C "$destination"
}

(
    flock 9
    if [ -f "$output/lib/libcairo.a" ] && [ -f "$output/lib/libpixman-1.a" ]; then
        exit 0
    fi

    work=$(mktemp -d "$cache/build.XXXXXXXX")
    trap 'rm -rf "$work"' EXIT
    trap 'exit 1' HUP INT TERM
    extract_release "pixman-$pixman_version" "$pixman_digest" "$work/pixman"
    extract_release "cairo-$cairo_version" "$cairo_digest" "$work/cairo"
    export EMCC_CORES=${EMCC_CORES:-2}
    printf 'int main(void) { return 0; }\n' > "$work/ports.c"
    "$compiler" "-sSUPPORT_LONGJMP=$longjmp" ${exceptions:+"$exceptions"} \
        --use-port=libpng --use-port=freetype "$work/ports.c" -o "$work/ports.js"

    prefix=$work/output
    mkdir -p "$work/pkgconfig"
    cat > "$work/pkgconfig/libpng.pc" <<EOF
Name: libpng
Description: PNG library from Emscripten
Version: 1.6
Requires: zlib
Libs: $sysroot/lib/wasm32-emscripten/libpng$suffix.a
Cflags: -I$sysroot/include
EOF
    cat > "$work/pkgconfig/freetype2.pc" <<EOF
Name: FreeType
Description: FreeType library from Emscripten
Version: $(pkg-config --modversion --with-path="$sysroot/lib/pkgconfig" freetype2)
Requires: zlib
Libs: $sysroot/lib/wasm32-emscripten/libfreetype$suffix.a
Cflags: -I$sysroot/include/freetype2
EOF
    cat > "$work/wasm.ini" <<EOF
[binaries]
c = '$compiler'
ar = '$toolchain/emar'
ranlib = '$toolchain/emranlib'
pkg-config = 'pkg-config'

[host_machine]
system = 'emscripten'
cpu_family = 'wasm32'
cpu = 'wasm32'
endian = 'little'

[properties]
needs_exe_wrapper = true
pkg_config_libdir = ['$prefix/lib/pkgconfig', '$work/pkgconfig', '$sysroot/lib/pkgconfig']

[built-in options]
c_args = ['-sSUPPORT_LONGJMP=$longjmp'${exceptions:+, '$exceptions'}]
c_link_args = ['-sSUPPORT_LONGJMP=$longjmp'${exceptions:+, '$exceptions'}]
EOF
    unset PKG_CONFIG_PATH PKG_CONFIG_LIBDIR PKG_CONFIG_SYSROOT_DIR
    configure() {
        library=$1
        shift
        meson setup "$work/$library-build" "$work/$library" \
            --cross-file "$work/wasm.ini" --prefix "$prefix" --libdir lib \
            --wrap-mode nofallback --default-library static --buildtype release \
            -Dauto_features=disabled "$@"
    }
    configure pixman
    meson compile -C "$work/pixman-build" -j 2
    meson install -C "$work/pixman-build" --no-rebuild

    configure cairo -Dfreetype=enabled -Dpng=enabled -Dzlib=enabled
    meson compile -C "$work/cairo-build" -j 2 cairo
    mkdir -p "$prefix/include/cairo"
    cp "$work/cairo-build/src/libcairo.a" "$prefix/lib/"
    cp "$work/cairo/src/cairo.h" "$work/cairo/src/cairo-ft.h" \
        "$work/cairo/src/cairo-pdf.h" "$work/cairo/src/cairo-deprecated.h" \
        "$work/cairo/src/cairo-version.h" "$work/cairo-build/src/cairo-features.h" \
        "$prefix/include/cairo/"
    {
        printf 'Cairo %s\nhttps://cairographics.org/releases/cairo-%s.tar.xz\n\n' \
            "$cairo_version" "$cairo_version"
        cat "$work/cairo/COPYING" "$work/cairo/COPYING-MPL-1.1" \
            "$work/cairo/COPYING-LGPL-2.1"
        printf '\nPixman %s\nhttps://cairographics.org/releases/pixman-%s.tar.xz\n\n' \
            "$pixman_version" "$pixman_version"
        cat "$work/pixman/COPYING"
        printf '\nFreeType from the Emscripten port\n\n'
        cat "$ports"/freetype/freetype-*/docs/FTL.TXT
        printf '\nlibpng from the Emscripten port\n\n'
        cat "$ports"/libpng/libpng-*/LICENSE
        printf '\nzlib from the Emscripten port\n\n'
        cat "$ports"/zlib/zlib-*/LICENSE
    } > "$prefix/licenses.txt"
    mv "$prefix" "$output"
) 9>"$cache/lock" >&2

printf '%s\n' "$output"
