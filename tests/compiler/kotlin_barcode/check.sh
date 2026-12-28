#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
export ZIRAN_ROOT=$PWD
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
build/ziran-compile source tests/compiler/kotlin_barcode/Barcode.kt -o "$out/barcode.zx"
build/ziran-run "$out/barcode.zx" | grep -Fx 'barcode OK'
