#!/usr/bin/env python3
"""Time the object-model lowering sites and a proxy-heavy producer.

Builds each program with the given compiler, then runs the portable image on
the given runner and, with --native, the native build. Reports the median of
--runs fresh processes and fails if any output differs from Node's."""
import argparse
import json
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
PROGRAMS = ('method-calls', 'proxy-produce')


def reference(name):
    source = (HERE / f'{name}.mjs').read_text().replace(
        'import { print } from "ziran";', 'const print = console.log;')
    return subprocess.check_output(['node', '--input-type=module', '--eval',
                                    source + '\nmain();'], text=True)


def timed(command, expected, runs):
    samples = []
    for _ in range(runs):
        start = time.perf_counter_ns()
        output = subprocess.check_output(command, text=True, timeout=600)
        samples.append((time.perf_counter_ns() - start) / 1e6)
        if output != expected:
            raise ValueError(f'{command[-1]}: output {output!r} differs from Node {expected!r}')
    return round(median(samples), 1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', type=Path, default=ROOT / 'build/ziran-compile')
    parser.add_argument('--runner', type=Path, default=ROOT / 'build/zx-core')
    parser.add_argument('--native', action='store_true')
    parser.add_argument('--runs', type=int, default=7)
    args = parser.parse_args()
    results = {}
    with tempfile.TemporaryDirectory(prefix='zx-object-model-') as directory:
        work = Path(directory)
        for name in PROGRAMS:
            expected = reference(name)
            image = work / f'{name}.zx'
            subprocess.check_call([args.compiler, 'build', HERE / f'{name}.mjs', '-o', image],
                                  cwd=ROOT)
            row = {'portable_ms': timed([args.runner, image], expected, args.runs)}
            if args.native:
                binary = work / name
                subprocess.check_call([args.compiler, 'build', image, '--target', 'native',
                                       '-o', binary], cwd=ROOT)
                row['native_ms'] = timed([binary], expected, args.runs)
            results[name] = row
    print(json.dumps(results, indent=2))


if __name__ == '__main__':
    main()
