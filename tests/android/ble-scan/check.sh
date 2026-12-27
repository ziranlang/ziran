#!/bin/bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
platform=${ANDROID_HOME:-$HOME/Android/Sdk}/platforms/android-36/android.jar
out=$(mktemp -d "${TMPDIR:-/tmp}/ble-scan.XXXXXXXX")
trap 'rm -rf "$out"' EXIT
javac --release 11 -classpath "$platform" -d "$out" \
    "$here/../../../android/java/com/ziran/app/ZxBleScan.java" "$here/BleScanTest.java"
java -ea -classpath "$out:$platform" com.ziran.app.BleScanTest
