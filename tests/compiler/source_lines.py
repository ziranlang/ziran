#!/usr/bin/env python3
"""Error traces name the source line of every function, in each language.

The lines are in a table at the end of the image. It holds no path, so two builds
in different folders are the same, and an image without it has the same code.
"""
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = Path(__file__).with_suffix('')
COMPILER, RUNNER = ROOT / 'build/ziran-compile', ROOT / 'build/ziran-run'
LINES = 32  # The feature bit of the table.
# The function and line of each frame of the program's own code.
CASES = {
    'lines.ts': ['read 25', '<init> 34'],
    'hot.ts': ['step 3', '<init> 10'],
    'lines.js': ['<lambda> 5', 'parse 3', '<init> 12'],
    'lines.py': ['get 12', 'main 24'],
    'Lines.java': ['<lambda>pick 6', '<lambda>main 14', 'main 19'],
    'lines.c': ['divide 4', 'main 10'],
    'lines.lua': ['depth 3', 'depth 5', 'depth 5', 'main chunk 10'],
}

# Runs the images named by its arguments in the browser's runner, interpreted and compiled.
BROWSER = """
import fs from "node:fs";
import { decode } from "./src/zx/format.ts";
import { Runtime } from "./src/platform/web/runtime.ts";
import { compileSource } from "./src/platform/web/compile.ts";
const traces = [];
for (const file of process.argv.slice(2)) {
  for (const compiled of [false, true]) {
    const program = decode(fs.readFileSync(file));
    const runtime = new Runtime(program, { write() {}, writeError() {} });
    if (compiled) {
      runtime.installCompiled((0, eval)(`(${compileSource(program)})`));
    }
    try {
      await runtime.start();
      traces.push("");
    } catch (error) {
      traces.push(error.stack);
    }
  }
}
console.log(JSON.stringify(traces));
"""


def run(*command, cwd=ROOT):
    return subprocess.run([str(c) for c in command], cwd=cwd, text=True, capture_output=True,
                          timeout=300, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))


def frames(done, name):
    assert done.returncode == 1, (name, done)
    shown = re.findall(r'^\t(\S+?):(\d+): in (.*)$', done.stderr, re.M)
    return [f'{function} {line}' for file, line, function in shown if not file.startswith('package:')]


def build(source, output, target='zx'):
    done = run(COMPILER, 'build', source, '--target', target, '-o', output, cwd=source.parent)
    assert not done.returncode, (source, done.stderr)
    return output


def table(image):
    """The bytes of the table of lines, which ends the image."""
    data = image.read_bytes()
    size, features = struct.unpack_from('<2I', data, 8)
    assert size == len(data), image
    return data if features & LINES else b''


def main():
    with tempfile.TemporaryDirectory(prefix='source-lines-') as temp:
        temp = Path(temp)
        one, two = temp / 'one', temp / 'a much longer folder name/two'
        for folder in (one, two):
            shutil.copytree(PROGRAMS, folder)
        for name, expected in CASES.items():
            image = build(one / name, one / f'{name}.zx')
            assert frames(run(RUNNER, image), name) == expected, (name, run(RUNNER, image).stderr)
            native = build(one / name, one / f'{name}.out', 'native')
            assert frames(run(native), name) == expected, (name, 'native', run(native).stderr)
            direct = run(COMPILER, 'run', one / name)
            assert frames(direct, name) == expected, (name, 'run', direct.stderr)
            other = build(two / name, two / f'{name}.zx')
            assert image.read_bytes() == other.read_bytes(), f'{name}: the folder changes the image'
            for part in (temp.name, str(Path.home())):
                assert part.encode() not in image.read_bytes(), f'{name}: names a private folder'
            # Lua has instructions for its lines, as its programs can ask for them.
            assert bool(table(image)) == (name != 'lines.lua'), name
        # Lua always runs in the engine written in C.
        names = [name for name in CASES if name != 'lines.lua']
        driver = ROOT / 'build/source-lines-browser.mts'
        driver.write_text(BROWSER.replace('"./src', f'"{ROOT}/src'))
        done = run('node', driver, *(one / f'{name}.zx' for name in names))
        assert not done.returncode, done.stderr
        traces = json.loads(done.stdout)
        for index, trace in enumerate(traces):
            name = names[index // 2]
            shown = re.findall(r'^    at (.*) \((\S+):(\d+)\)$', trace, re.M)
            assert [f'{function} {line}' for function, _, line in shown] == CASES[name], (name, 'compiled' if index % 2 else 'browser', trace)
        # Lines of packages in C are for `ziran run` only, their functions always have a name.
        lua = run(RUNNER, one / 'lines.lua.zx').stderr, run(COMPILER, 'run', one / 'lines.lua').stderr
        assert not re.search(r'package://\S+\.c:\d+: in', lua[0]) and 'package://ziran/lua/' in lua[0], lua[0]
        assert re.search(r'package://ziran/lua/\S+\.c:\d+: in \w+', lua[1]), lua[1]
    print('PASS source lines: seven programs in an image, native, with ziran run and in the browser runner')


if __name__ == '__main__':
    main()
