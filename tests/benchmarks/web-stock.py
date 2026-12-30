#!/usr/bin/env python3
"""Alternate stock and source web builds on identical inputs with separate caches."""
import argparse
import gzip
import hashlib
import json
import math
import os
from pathlib import Path
import resource
import statistics
import subprocess
import tempfile
import time

import psutil

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'


def build(source, folder, env):
    folder.mkdir()
    command = [COMPILER, 'build', source, '--target', 'web', '-o', folder / 'app']
    peaks = dict(rss=0, private=0, processes=0, threads=0)
    before = resource.getrusage(resource.RUSAGE_CHILDREN)
    start = time.perf_counter()
    with subprocess.Popen(command, env=env, stdout=subprocess.DEVNULL) as process:
        root = psutil.Process(process.pid)
        while process.poll() is None:
            current = dict.fromkeys(peaks, 0)
            try:
                children = root.children(recursive=True)
            except psutil.NoSuchProcess:
                break
            for child in [root, *children]:
                try:
                    memory = child.memory_full_info()
                    current['threads'] += child.num_threads()
                    current['rss'] += memory.rss
                    current['private'] += memory.uss
                    current['processes'] += 1
                except psutil.NoSuchProcess:
                    pass
            for key in peaks:
                peaks[key] = max(peaks[key], current[key])
            try:
                process.wait(timeout=0.02)
            except subprocess.TimeoutExpired:
                pass
    if process.returncode:
        raise subprocess.CalledProcessError(process.returncode, command)
    elapsed = time.perf_counter() - start
    after = resource.getrusage(resource.RUSAGE_CHILDREN)
    cpu = after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime
    return dict(ms=round(elapsed * 1000, 2), cpu_ms=round(cpu * 1000, 2), **peaks)


def measure(work, packs, workload, cold, rounds):
    source = work / ('entry.lua' if workload == 'console' else 'entry.tsx')
    template = ('print(%d)\n' if workload == 'console' else
                'export default <window title="Example" w={240} h={180}><p>value %d</p></window>;\n')
    source.write_text(template % 42)
    previous = None
    for case, count in [('cold', cold), ('warm', rounds), ('edit', rounds)]:
        samples = {'stock': [], 'source': []}
        for i in range(count):
            if case == 'edit':
                source.write_text(template % (100 + i))
            if case == 'cold':
                cache = work / f'cache-{i}'
                cache.mkdir()
            pair = {}
            for mode in (reversed(samples) if i % 2 else samples):
                folder = work / f'{case}-{i}-{mode}'
                env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(cache / mode))
                env.pop('ZIRAN_WEB_PREVIEW', None)
                if mode == 'stock':
                    env.pop('ZIRAN_WEB_ENGINE', None)
                    env.update(PATH='', ZIRAN_WEB_STOCK=str(packs), HOME=str(work))
                else:
                    env['ZIRAN_WEB_ENGINE'] = 'build'
                samples[mode].append(build(source, folder, env))
                pair[mode] = {f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in folder.iterdir()}
            assert pair['stock'] == pair['source'] and len(pair['stock']) == 5, pair
            image = pair['stock']['app-web.zx']
            if previous:
                assert (previous != image) == (case == 'edit')
            previous = image
            if i == 0:
                files = [f.read_bytes() for f in folder.iterdir()]
                size = sum(map(len, files))
                compressed = sum(len(gzip.compress(data, mtime=0)) for data in files)
        for mode, rows in samples.items():
            values = sorted(row['ms'] for row in rows)
            print(json.dumps(dict(workload=workload, case=case, mode=mode,
                                  median_ms=statistics.median(values),
                                  p95_ms=values[math.ceil(count * .95) - 1],
                                  first_bytes=size, first_gzip_bytes=compressed,
                                  samples=rows)), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('packs', type=Path)
    parser.add_argument('workload', choices=['console', 'view'])
    parser.add_argument('--cold', type=int, default=5)
    parser.add_argument('--rounds', type=int, default=20)
    args = parser.parse_args()
    if min(args.cold, args.rounds) < 1:
        parser.error('sample counts must be positive')
    with tempfile.TemporaryDirectory(prefix='web-stock-bench-') as tmp:
        measure(Path(tmp), args.packs.resolve(), args.workload, args.cold, args.rounds)


if __name__ == '__main__':
    main()
