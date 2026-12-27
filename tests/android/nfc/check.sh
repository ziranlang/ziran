#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/zx-nfc.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
export JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx128m -XX:+UseSerialGC'
javac --release 11 -classpath "$tmp" -d "$tmp" android/*/*.java ZxNfcTest.java \
    ../../../android/java/com/ziran/app/ZxNfc.java
java -cp "$tmp" com.ziran.app.ZxNfcTest
