#!/bin/sh
# Android's signer rewrites legacy zero padding as 0xd935 alignment records.
# Emit the final records in the unsigned APK so apksigcopier sees the same bytes.
set -eu
input=$1
output=$2
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
. "$root/tools/kept.sh"
revision=9401d827a2404827ec3de6cb90a879d9fbd3f60d
digest=a6ab434128cf796d8eb9c1b9e143249e56b35ddca5f5302e61e43d592ab549c9
tool=$3/zipalign.py
keep_in "$3"
fetch "https://raw.githubusercontent.com/obfusk/reproducible-apk-tools/$revision/zipalign.py" "$tool" "$digest"
python3 "$tool" --replace --pad-like-apksigner 4 "$input" "$output"
