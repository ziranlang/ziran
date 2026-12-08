#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."

# Builds the pinned liboqs (0.16.0) static library into the stable native
# dependency prefix. Downloads the upstream archive once, verifies its digest,
# and never clones or vendors source. The archive extract and build tree stay
# under ignored build/dependencies/; libraries, headers and pkg-config
# metadata land in build/dependencies/liboqs/, which modules/oqs/service.json
# references for native links.
commit=3ad27a398f00c7066585aca4c5d2f210991f119b
digest=70ab2c8a4f422d294e5ac0e8476923757f5a1c1ab18783d3985a86e55f6daabe
root=$PWD
cache=$root/build/dependencies/liboqs-$commit
archive=$cache/liboqs-$commit.tar.gz
source=$cache/source
prefix=$root/build/dependencies/liboqs

mkdir -p "$cache"
if [ ! -f "$archive" ]; then
    curl -fsSL -o "$archive.download" \
        "https://github.com/open-quantum-safe/liboqs/archive/$commit.tar.gz"
    mv "$archive.download" "$archive"
fi
printf '%s  %s\n' "$digest" "$archive" | sha256sum -c -
if [ ! -f "$source/CMakeLists.txt" ]; then
    mkdir -p "$source"
    tar -xzf "$archive" --strip-components=1 -C "$source"
fi

# The same minimal portable configuration as the original liboqs module:
# only ML-DSA-44 and ML-KEM-768, generic code, no OpenSSL, no shared library.
cmake -S "$source" -B "$cache/build" \
    -DCMAKE_BUILD_TYPE=MinSizeRel -DBUILD_SHARED_LIBS=OFF \
    -DOQS_BUILD_ONLY_LIB=ON -DOQS_USE_OPENSSL=OFF -DOQS_DIST_BUILD=OFF \
    -DOQS_OPT_TARGET=generic '-DOQS_MINIMAL_BUILD=SIG_ml_dsa_44;KEM_ml_kem_768' \
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib
cmake --build "$cache/build" --target oqs -j2
cmake --install "$cache/build"
