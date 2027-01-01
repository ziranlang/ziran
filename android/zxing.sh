#!/bin/sh
# Resolve the exact ZXing core artifact used by the barcode service.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
. "$root/tools/kept.sh"
version=3.5.4
digest=71de5d89341b5fcf5dd89da7f44e84d825d0e084cdf3ec77c9abe26b0f0ceb13
if [ -n "${ZIRAN_ANDROID_ZXING_JAR:-}" ]; then
    jar=$(realpath "$ZIRAN_ANDROID_ZXING_JAR")
    printf '%s  %s\n' "$digest" "$jar" | sha256sum -c - >/dev/null
else
    jar=$1/zxing.jar
    keep_in "$1"
    fetch "https://repo.maven.apache.org/maven2/com/google/zxing/core/$version/core-$version.jar" "$jar" "$digest"
fi
printf '%s\n' "$jar"
