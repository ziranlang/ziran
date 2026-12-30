#!/bin/sh
# Exercise the checkout entry points from outside the SDK, without a device.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
touch ziran.toml
echo 'console.log(61723);' > probe.ts
for command in zx2native zx2wasm zx2apk; do
    if "$root/$command" probe.ts; then
        echo "$command accepted source" >&2
        exit 1
    fi
done
ZIRAN_DISTRIBUTION=direct "$root/ziran" build probe.ts -o build/app.zx
rm probe.ts
sha256sum build/app.zx > image.sha256
"$root/ziran" zx2native build/app.zx -o build/local
test "$("$root/ziran" run build/app.zx)" = 61723
result=$(build/local)
test "$result" = 61723
"$root/ziran" zx2wasm build/app.zx -o build/browser.wasm
cmp build/app.zx build/browser-web.zx
node --input-type=module <<'JS'
import assert from 'node:assert/strict';
import fs from 'node:fs';
import create from './build/browser-native-module.mjs';
const image = fs.readFileSync('build/browser-web.zx');
let output = '', started;
const w = await create({
  wasmBinary: fs.readFileSync('build/browser.wasm'),
  zxHostNow: () => performance.now(),
  zxHostWrite(at, length) {
    output += new TextDecoder().decode(w.HEAPU8.subarray(at, at + length));
  },
  zxHostStarted(ok) { started = ok; }
});
const buffer = w._zx_web_alloc(image.length);
w.HEAPU8.set(image, buffer);
assert(w._zx_web_program_take(buffer, image.length) > 0);
w._zx_web_init(0, 0);
w._zx_web_start();
assert.equal(started, 1);
assert.equal(output.trim(), '61723');
w._zx_web_dispose();
JS
ZIRAN_ANDROID_ABIS=arm64-v8a "$root/ziran" zx2apk build/app.zx -o build/mobile.apk
unzip -p build/mobile.apk assets/app.zx | cmp build/app.zx -
python3 - <<'PY'
from zipfile import ZipFile
with ZipFile('build/mobile.apk') as apk:
    for name, magic in [('classes.dex', b'dex\n'), ('lib/arm64-v8a/libziran.so', b'\x7fELF')]:
        with apk.open(name) as entry:
            assert entry.read(4) == magic, name
PY
sha256sum -c image.sha256
echo 'PASS saved image through native, WebAssembly and Android'
