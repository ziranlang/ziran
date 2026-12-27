#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
jar=${1:?Supply the path to com.google.zxing:core:3.5.4}
printf '%s  %s\n' 71de5d89341b5fcf5dd89da7f44e84d825d0e084cdf3ec77c9abe26b0f0ceb13 "$jar" | sha256sum -c -
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
javac --release 8 -cp "$jar" -d "$out" android/optional/zxing/com/ziran/app/ZxBarcode.java tests/android/zxing/ZxBarcodeTest.java
java -cp "$out:$jar" ZxBarcodeTest
