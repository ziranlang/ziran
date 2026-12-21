#!/usr/bin/env python3
"""Run the same dependent lookups in native ZX and the installed LuaJIT.

From the SDK root run python3 tests/benchmarks/lua/tables.py. Times are
process CPU ns per loop iteration, including both accesses in nested and
update. Exclude construction, warmup, validation and process startup.
"""

import argparse
from hashlib import sha256
from itertools import permutations
import math
import os
from pathlib import Path
import shlex
from statistics import median
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCE = HERE / 'tables.lua'
CASES = ('dense', 'field', 'mixed', 'nested', 'update')


def build_luajit(folder):
    host = folder / 'luajit'
    flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'luajit'], text=True)
    subprocess.run(['cc', HERE.parent / 'zx01/comparison/luajit-host.c', '-o', host,
                    *shlex.split(flags)], check=True)
    driver = folder / 'jit.lua'
    driver.write_text('assert(jit.status())\nprint(jit.version)\ndofile(arg[1])\n'
                      'assert(jit.status() and require("jit.util").traceinfo(1))\n')
    return [host, driver, SOURCE, '']


def build(folder):
    compiler = ROOT / 'build/ziran-compile'
    image, native = folder / 'tables.zx', folder / 'tables'
    reference = build_luajit(folder)
    subprocess.run([compiler, 'encode', SOURCE, '-o', image], check=True)
    subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], check=True)
    subprocess.run([compiler, 'build', image, '--target', 'native', '-o', native], check=True)
    print('source SHA-256', sha256(SOURCE.read_bytes()).hexdigest())
    print('image SHA-256', sha256(image.read_bytes()).hexdigest())
    return {'ZX': [native], 'LuaJIT': reference}, image


def sample(name, command, steps, *, announce=False):
    rows = subprocess.check_output(command, env=dict(os.environ, ZX_TABLE_STEPS=str(steps)),
                                   text=True, timeout=180).splitlines()
    if name == 'LuaJIT':
        version = rows.pop(0) if rows else ''
        if not version.startswith('LuaJIT 2.1'):
            raise ValueError(version)
        if announce:
            print(version, 'JIT enabled, compiled trace present')
    if len(rows) != len(CASES):
        raise ValueError(rows[:6])
    times = {}
    for case, row in zip(CASES, rows):
        label, result, checksum, seconds = row.split()
        # The last 251 writes visit every slot once. Their mean is steps - 125.
        expected = 251 * (steps - 125) if case == 'update' else 0
        elapsed = float(seconds)
        if (label != case or int(result) != 1 + (73 * steps) % 251 or
                int(checksum) != expected or not math.isfinite(elapsed) or elapsed <= 0):
            raise ValueError((name, row, steps))
        times[case] = elapsed * 1e9 / steps
    return times


def compare(commands, steps, rounds):
    samples = {name: [] for name in commands}
    orders = tuple(permutations(commands))
    print('round engine', *CASES, '(CPU ns/iteration)')
    for i in range(rounds):
        for name in orders[i % len(orders)]:
            row = sample(name, commands[name], steps, announce=i == 0)
            samples[name].append(row)
            print(i + 1, name, *(f'{row[case]:.3f}' for case in CASES), flush=True)
    print(f'{rounds} rounds of {steps} iterations, medians in CPU ns/iteration')
    print('case', *commands, 'LuaJIT/ZX (target >10)')
    for case in CASES:
        times = {name: median(row[case] for row in rows) for name, rows in samples.items()}
        print(case, *(f'{t:.3f}' for t in times.values()), f"{times['LuaJIT']/times['ZX']:.5f}")
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--steps', type=int, default=1000003)
    parser.add_argument('--rounds', type=int, default=6)
    args = parser.parse_args()
    if args.steps < 10007 or args.rounds < 1:
        parser.error('need at least 10007 steps and one round')
    os.environ['ZIRAN_ROOT'] = str(ROOT)
    with tempfile.TemporaryDirectory() as path:
        commands, image = build(Path(path))
        sample('interpreter', [ROOT / 'build/ziran-run', image], 10009)
        compare(commands, args.steps, args.rounds)


if __name__ == '__main__':
    main()
