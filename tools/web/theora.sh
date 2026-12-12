#!/bin/sh
set -eu
compiler=$(realpath "$(command -v "$1")")
toolchain=$(dirname "$compiler")
case "$2" in
    wasm) exceptions=-fwasm-exceptions ;;
    emscripten) exceptions= ;;
    *) exit 2 ;;
esac
cache=${XDG_CACHE_HOME:-$HOME/.cache}/ziran/web-theora
mkdir -p "$cache"
cache=$(realpath "$cache")
key=$( { sha256sum < "$0"; "$compiler" --version; echo "$compiler $2"; } | sha256sum)
output=$cache/theora-${key%% *}
fetch_library() {
    archive=$cache/$2.tar.xz
    if [ ! -f "$archive" ]; then
        curl -fsSL -o "$work/download" "https://downloads.xiph.org/releases/$1/$2.tar.xz"
        printf '%s  %s\n' "$3" "$work/download" | sha256sum -c -
        mv "$work/download" "$archive"
    fi
    printf '%s  %s\n' "$3" "$archive" | sha256sum -c -
    tar -xf "$archive" -C "$work"
    cp -R "$work/$2/include/$1" "$work/output/include/"
    cat "$work/$2/COPYING" >> "$work/output/licenses.txt"
}
(
    flock 9
    if [ -f "$output/lib/libtheoradec.a" ]; then exit 0; fi
    work=$(mktemp -d "$cache/build.XXXXXXXX")
    trap 'rm -rf "$work"' EXIT
    trap 'exit 1' HUP INT TERM
    cd "$work"
    mkdir -p output/include output/lib
    fetch_library ogg libogg-1.3.5 c4d91be36fc8e54deae7575241e03f4211eb102afb3fc0775fbbc1b740016705
    fetch_library theora libtheora-1.2.0 ebdf77a8f5c0a8f7a9e42323844fa09502b34eb1d1fece7b5f54da41fe2122ec
    # Supply the fixed-width C99 types for the wasm32 target.
    sed -e 's/@INCLUDE_[A-Z0-9_]*@/1/g' -e 's/@USIZE\([0-9]*\)@/uint\1_t/g' \
        -e 's/@SIZE\([0-9]*\)@/int\1_t/g' output/include/ogg/config_types.h.in > output/include/ogg/config_types.h
    set -- libogg-1.3.5/src/bitwise.c libogg-1.3.5/src/framing.c
    for unit in apiwrapper bitpack decapiwrapper decinfo decode dequant fragment huffdec idct info internal quant state; do
        set -- "$@" "libtheora-1.2.0/lib/$unit.c"
    done
    # Both libraries have a bitwise reader. Build only the decoder objects.
    "$compiler" -O3 $exceptions -Ioutput/include -c "$@"
    "$toolchain/emar" rcs output/lib/libtheoradec.a ./*.o
    mv output "$output"
) 9>"$cache/lock" >&2
printf '%s\n' "$output"
