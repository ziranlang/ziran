#!/bin/sh
set -eu

# Only cross-compiled metadata belongs in an Android link. Never search the
# workstation's pkg-config directories when an Android package is missing.
abi=$1
manifest=$2
crypto=${3:-}
case "$abi" in
    armeabi-v7a|arm64-v8a|x86|x86_64) ;;
    *) echo "unsupported Android ABI: $abi" >&2; exit 1 ;;
esac
set --
while IFS= read -r package; do
    if [ -n "$package" ]; then set -- "$@" "$package"; fi
done < "$manifest"
if [ "$#" -eq 0 ]; then exit 0; fi
deps=${ZIRAN_ANDROID_DEPS:-$PWD/build/android-deps}
case "$deps" in /*) ;; *) deps=$PWD/$deps ;; esac
prefix=$deps/$abi
export PKG_CONFIG_PATH=
export PKG_CONFIG_SYSROOT_DIR=
export PKG_CONFIG_LIBDIR=${crypto:+$crypto/lib/pkgconfig:}$prefix/lib/pkgconfig:$prefix/share/pkgconfig
if ! pkg-config --define-prefix --exists "$@"; then
    echo "Android dependencies are missing for $abi under $prefix" >&2
    pkg-config --define-prefix --print-errors --exists "$@"
    exit 1
fi
# Installed .pc files can retain the absolute prefix from a moved checkout.
pkg-config --define-prefix --static --cflags --libs "$@"
