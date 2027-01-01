#!/bin/sh
set -eu

root=$1
compiler=$(realpath "$(command -v "$2")")
toolchain=$(dirname "$compiler")
version=3.5.10
digest=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
. "$root/tools/kept.sh"
recipe=$(sha256sum < "$0")
compiler_version=$("$compiler" --version)
key=$(printf '%s\n' "$recipe" "$compiler" "$compiler_version" | sha256sum)
output=$tools/web/openssl

(
    keep_in "$tools/web"
    if is_kept openssl "$key"; then exit 0; fi
    start_work
    archive=$work/openssl.tar.gz
    fetch "https://github.com/openssl/openssl/releases/download/openssl-$version/openssl-$version.tar.gz" \
        "$archive" "$digest"

    mkdir -p "$work/source" "$work/build" "$work/output/include/openssl"
    tar -xzf "$archive" --strip-components=1 -C "$work/source"
    cd "$work/build"
    CC="$compiler" AR="$toolchain/emar" RANLIB="$toolchain/emranlib" \
        "$work/source/Configure" linux-generic32 -DL_ENDIAN \
        no-shared no-module no-asm no-tests no-docs no-apps no-threads no-dso \
        no-sock no-posix-io no-ui-console no-engine no-legacy
    make -s -j2 build_generated
    make -s -j2 libcrypto.a

    cp "$work/source"/include/openssl/*.h "$work/output/include/openssl/"
    cp include/openssl/*.h "$work/output/include/openssl/"
    mv libcrypto.a "$work/output/"
    keep "$work/output" openssl "$key"
) >&2

printf '%s\n' "$output"
