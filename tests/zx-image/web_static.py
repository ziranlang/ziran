#!/usr/bin/env python3
"""Exercise both WASM image ownership contracts on a web build with resources."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CHECK = r'''
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {pathToFileURL} from 'node:url';
const prefix = process.argv[1];
const {default: create} = await import(pathToFileURL(prefix + '-native-module.mjs'));
const image = fs.readFileSync(prefix + '-web.zx');
const wasmBinary = fs.readFileSync(prefix + '.wasm');
const open = () => create({wasmBinary, zxHostNow: () => performance.now()});
const resources = [];
for (const take of [false, true]) {
  const w = await open();
  const buffer = w._zx_web_alloc(image.length);
  w.HEAPU8.set(image, buffer);
  const load = take ? w._zx_web_program_take : w._zx_web_program_load;
  assert(load(buffer, image.length) > 0);
  if (!take) {
    w.HEAPU8.fill(0, buffer, buffer + image.length);
    w._zx_web_free(buffer);
  }
  const replacement = w._zx_web_alloc(image.length);
  w.HEAPU8.fill(0, replacement, replacement + image.length);
  assert(w._zx_web_program_take(replacement, image.length) < 0);
  w._zx_web_free(replacement);
  const count = w._zx_web_resource_count();
  assert(count > 0);
  if (take) assert.equal(count, resources.length);
  for (let i = 0; i < count; ++i) {
    const at = w._zx_web_resource_bytes(i), length = w._zx_web_resource_length(i);
    const bytes = w.HEAPU8.slice(at, at + length);
    if (take) {
      assert(at >= buffer && at + length <= buffer + image.length);
      assert.deepEqual(bytes, resources[i]);
    } else {
      assert(image.includes(bytes));
      resources.push(bytes);
    }
  }
}
// Exercise late validation after the loader has already seen resource payloads.
for (const length of [3, image.length - 4, image.length - 1]) {
  const w = await open();
  const buffer = w._zx_web_alloc(length);
  w.HEAPU8.set(image.subarray(0, length), buffer);
  assert(w._zx_web_program_take(buffer, length) < 0);
  w._zx_web_free(buffer);
  for (let i = 0; i < w._zx_web_resource_count(); ++i) {
    assert.equal(w._zx_web_resource_bytes(i), 0);
    assert.equal(w._zx_web_resource_length(i), 0);
  }
}
console.log('PASS web image ownership', resources.length, 'resources');
'''


def main():
    with tempfile.TemporaryDirectory() as directory:
        if len(sys.argv) > 1:
            prefix = Path(sys.argv[1]).resolve()
        else:
            prefix = Path(directory) / 'index'
            # A preview engine retains the hosted resource inspection exports.
            compiler = ROOT / os.environ.get('BUILD_DIR', 'build') / 'ziran-compile'
            source = Path(__file__).resolve().parent / 'view-three' / 'main.tsx'
            subprocess.run([compiler, 'build', source, '--target', 'web', '-o', prefix],
                           check=True, env=dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_WEB_PREVIEW='1'))
        assert '_zx_web_program_take' in prefix.with_suffix('.js').read_text()
        subprocess.run(['node', '--input-type=module', '-e', CHECK, prefix], check=True)


if __name__ == '__main__':
    main()
