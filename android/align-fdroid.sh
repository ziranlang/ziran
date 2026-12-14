#!/bin/sh
# Android's signer rewrites legacy zero padding as 0xd935 alignment records.
# Emit the final records in the unsigned APK so apksigcopier sees the same bytes.
set -eu
input=$1
output=$2
cache=$3
revision=9401d827a2404827ec3de6cb90a879d9fbd3f60d
digest=a6ab434128cf796d8eb9c1b9e143249e56b35ddca5f5302e61e43d592ab549c9
tool=$cache/zipalign-$revision.py
mkdir -p "$cache"
if [ ! -f "$tool" ]; then
    temp=$(mktemp "$cache/zipalign.XXXXXXXX")
    trap 'rm -f "$temp"' EXIT
    curl -fsSL --retry 3 "https://raw.githubusercontent.com/obfusk/reproducible-apk-tools/$revision/zipalign.py" -o "$temp"
    printf '%s  %s\n' "$digest" "$temp" | sha256sum -c - >/dev/null
    mv "$temp" "$tool"
fi
printf '%s  %s\n' "$digest" "$tool" | sha256sum -c - >/dev/null
python3 "$tool" --replace --pad-like-apksigner 4 "$input" "$output"
