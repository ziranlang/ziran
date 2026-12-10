#!/bin/sh
set -eu

root=$1
compiler=$(realpath "$(command -v "$2")")
toolchain=$(dirname "$compiler")
version=3.5.10
digest=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
cache=${XDG_CACHE_HOME:-$HOME/.cache}/ziran/web-openssl
mkdir -p "$cache"
cache=$(realpath "$cache")

recipe=$(sha256sum < "$0")
compiler_version=$("$compiler" --version)
key=$(printf '%s\n' "$recipe" "$compiler" "$compiler_version" | sha256sum)
output=$cache/openssl-$version-${key%% *}

(
    flock 9
    if [ -f "$output/libcrypto.a" ] && [ -f "$output/include/openssl/evp.h" ]; then
        exit 0
    fi

    work=$(mktemp -d "$cache/build.XXXXXXXX")
    trap 'rm -rf "$work"' EXIT
    trap 'exit 1' HUP INT TERM
    archive=$root/build/dependencies/openssl-$version/openssl-$version.tar.gz
    if [ ! -f "$archive" ]; then
        archive=$cache/openssl-$version.tar.gz
        if [ ! -f "$archive" ]; then
            curl -fsSL -o "$work/openssl.tar.gz" \
                "https://github.com/openssl/openssl/releases/download/openssl-$version/openssl-$version.tar.gz"
            printf '%s  %s\n' "$digest" "$work/openssl.tar.gz" | sha256sum -c -
            mv "$work/openssl.tar.gz" "$archive"
        fi
    fi
    printf '%s  %s\n' "$digest" "$archive" | sha256sum -c -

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
    if [ -d "$output" ]; then
        rm -rf "$output"
    fi
    mv "$work/output" "$output"
) 9>"$cache/lock" >&2

printf '%s\n' "$output"
