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
root=$(CDPATH='' cd -- "$(dirname -- "$0")/../.." && pwd)
. "$root/tools/kept.sh"
key=$( { sha256sum < "$0"; "$compiler" --version; echo "$compiler $longjmp"; } | sha256sum)
output=$tools/web/$longjmp/theora
fetch_library() {
    archive=$work/$2.tar.xz
    fetch "https://downloads.xiph.org/releases/$1/$2.tar.xz" "$archive" "$3"
    tar -xf "$archive" -C "$work"
    cp -R "$work/$2/include/$1" "$work/output/include/"
    cat "$work/$2/COPYING" >> "$work/output/licenses.txt"
}
(
    keep_in "$tools/web/$longjmp"
    if is_kept theora "$key"; then exit 0; fi
    start_work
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
    keep output theora "$key"
) >&2
printf '%s\n' "$output"
