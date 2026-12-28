#!/bin/bash
# Run the same image as the Moto app with Linux service stubs.
set -euo pipefail
cd "$(dirname "$0")/../../.."
export ZIRAN_ROOT=$PWD ZIRAN_DISTRIBUTION=direct
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
app=${1:-../../kryon/sleep}/src/main/java/xyz/waozi/sleep
build/ziran-compile source tests/android/camera/CameraActivity.kt "$app/ScanChallenge.kt" \
    "$app/SmileChallenge.kt" -o "$out/challenges.zx"
cc -std=gnu11 -Isrc -Imodules/host -Wl,--export-dynamic -o "$out/run" \
    tests/compiler/kotlin_camera/challenges.c modules/crypto/{hashes,ciphers,native,pbkdf2,openssl,open_file,derive_job}.c \
    modules/private-storage/posix.c modules/react/platform.c modules/react/pictures.c modules/scroll/host.c \
    modules/host/services.c modules/host/activity-lifecycle/native.c modules/json/host.c src/zx/context.c src/zx/apps.c \
    build/zx-view.so build/zx-html.so -Wl,--whole-archive build/libzx.a -Wl,--no-whole-archive \
    $(pkg-config --cflags --libs gtk+-3.0) -lcrypto -l:libcurl.so.4 -lm -ldl -lpthread
check() {
    "$out/run" "$out/challenges.zx" "$1" "$2" >"$out/result"
    [[ $(cat "$out/result") == "$3" ]]
    echo "$1 $2 passed"
}
check QR granted scan
check Barcode granted scan
check NFC enabled scan
check NFC missing ''
check QR denied ''
check Smile denied ''
check Smile failure ''
check Smile granted smile
