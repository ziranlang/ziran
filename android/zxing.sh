#!/bin/sh
# Resolve the exact ZXing core artifact used by the barcode service.
set -eu
version=3.5.4
digest=71de5d89341b5fcf5dd89da7f44e84d825d0e084cdf3ec77c9abe26b0f0ceb13
cache=$1
jar=$cache/core-$version.jar
if [ -n "${ZIRAN_ANDROID_ZXING_JAR:-}" ]; then
    jar=$(realpath "$ZIRAN_ANDROID_ZXING_JAR")
elif [ ! -f "$jar" ]; then
    mkdir -p "$cache"
    temp=$(mktemp "$cache/zxing.XXXXXXXX")
    trap 'rm -f "$temp"' EXIT
    curl -fsSL --retry 2 "https://repo.maven.apache.org/maven2/com/google/zxing/core/$version/core-$version.jar" -o "$temp"
    printf '%s  %s\n' "$digest" "$temp" | sha256sum -c - >/dev/null
    mv "$temp" "$jar"
fi
printf '%s  %s\n' "$digest" "$jar" | sha256sum -c - >/dev/null
printf '%s\n' "$jar"
