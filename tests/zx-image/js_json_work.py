#!/usr/bin/env python3
"""Count the ZX instructions JSON takes per character, so it can't become slow unseen."""
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]

# Instructions per character, about half as much again as measured on 22 December
# 2026. Reading a document one character at a time took two to a hundred times that.
LIMITS = {
    'text write': 17,
    'text read': 17,
    'escapes write': 100,
    'escapes read': 140,
    'fractions write': 28,
    'fractions read': 85,
    'records write': 100,
    'records read': 100,
}

DRIVER = '''
import fs from "node:fs";
import { decode } from "./src/zx/format.ts";
import { installReader } from "./src/zx/reader.ts";
import reader from "./build/zx-reader.wasm";
import { Runtime } from "./src/platform/web/runtime.ts";
installReader(reader);
const program = decode(fs.readFileSync(IMAGE));
let count = 0, name = "", before = 0;
for (const fn of program.functions) {
  fn.code = new Proxy(fn.code, {
    get(code, key) {
      if (key !== "length") count++;
      return code[key];
    }
  });
}
await new Runtime(program, {
  write(text) {
    const [word, ...rest] = text.split(" ");
    if (word === "start") {
      name = rest.join(" ");
      before = count;
    } else if (word === "end") {
      console.log(name + ":" + (count - before) / Number(rest[0]));
    }
  }
}).start();
'''


def run(*args, **kwargs):
    return subprocess.run(args, cwd=ROOT, text=True, check=True, stdout=subprocess.PIPE, **kwargs).stdout


def main():
    image = ROOT / 'build/js-json-work.zx'
    bundle = ROOT / 'build/js-json-work.mjs'
    run('build/ziran-compile', 'build', 'tests/zx-image/js_json_work.mjs', '-o', str(image))
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm', '--target=es2022',
        '--loader:.wasm=binary', '--outfile=' + str(bundle), input=DRIVER.replace('IMAGE', repr(str(image))))
    counted = dict(line.split(':') for line in run('node', str(bundle)).splitlines())
    if counted.keys() != LIMITS.keys():
        sys.exit(f'JSON work: unexpected cases {sorted(counted)}')
    slow = []
    for name, limit in LIMITS.items():
        work = float(counted[name])
        print(f'JSON {name}: {work:.2f} instructions per character, limit {limit}')
        if work > limit:
            slow.append(name)
    if slow:
        sys.exit('JSON needs too many instructions: ' + ', '.join(slow))


if __name__ == '__main__':
    main()
