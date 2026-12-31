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
import shutil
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


PYTHON = ('os_current_dir', 'loop_sendfile')


def entry(work, workload, number, env):
    if workload in PYTHON:
        # Stage the same verified input for both builders. The Python frontend
        # still invokes Python 3, which is absent from the offline PATH.
        fixture = ROOT / 'tests/coverage/python/programs' / (workload + '.py')
        source = work / fixture.name
        source.write_text(fixture.read_text() + f'\nprint({number})\n')
        image = work / 'entry.zx'
        subprocess.run([COMPILER, 'build', source, '-o', image], env=env,
                       stdout=subprocess.DEVNULL, check=True)
        return image
    if workload == 'console':
        source = work / 'entry.lua'
        source.write_text(f'print({number})\n')
    elif workload == 'view':
        source = work / 'entry.tsx'
        source.write_text(f'export default <window title="Example" w={{240}} h={{180}}><p>value {number}</p></window>;\n')
    elif workload == 'http':
        source = work / 'entry.ts'
        request = json.dumps(dict(op='execute', url='http://127.0.0.1/reply.txt', method='GET',
                                  body='', timeout=5000, maxBytes=1000, headers=[]))
        source.write_text(f"""import {{ service }} from 'ziran';
const http = service('http');
console.log({number}, http('{request}'));
""")
    else:
        source = work / 'entry.ts'
        image = ROOT / 'examples/module-libraries/fixtures/qr.avif'
        source.write_text(f"""import {{ decode }} from 'ziran/avif/avif';
import image from '{os.path.relpath(image, work)}';
const result = decode(image);
console.log({number}, result?.width, result?.height);
""")
    return source


def verify_page(folder, workload, number, env):
    if workload == 'view':
        expected = f'value {number}'
    elif workload == 'http':
        expected = f'local-response-{number}'
        (folder / 'reply.txt').write_text(expected)
    else:
        # Run the exact portable image from the offline build in an isolated cwd.
        run = folder / 'native'
        run.mkdir()
        result = subprocess.run([COMPILER, 'run', folder / 'app-web.zx'], cwd=run,
                                env=env, stdout=subprocess.PIPE, text=True, timeout=90, check=True)
        expected = result.stdout.rstrip('\n')
        if workload == 'avif':
            assert expected == f'{number} 148 148', expected
        else:
            assert expected.splitlines()[-1] == str(number), expected
    subprocess.run(['node', ROOT / 'tests/zx-image/web_engines.mjs', folder / 'app.html', expected],
                   env=env, check=True, timeout=90)


def measure(work, packs, workload, cold, rounds, check):
    base = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_WEB_')}
    base['ZIRAN_ROOT'] = str(ROOT)
    source = entry(work, workload, 42, base)
    if workload not in ('console', 'view'):
        prepare = dict(base, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_PREPARE_PROVIDER=str(packs))
        subprocess.run([COMPILER, 'build', source, '--target', 'web', '-o', work / 'prepare/app'],
                       env=prepare, stdout=subprocess.DEVNULL, check=True)
    previous = None
    cases = [('warm', 1), ('edit', 1)] if check else [('cold', cold), ('warm', rounds), ('edit', rounds)]
    cache = work / 'cache'
    if check:
        tracer = shutil.which('strace')
        if not tracer:
            raise RuntimeError('--check requires strace to verify offline compilation')
        trace = work / 'offline.trace'
        cache.mkdir()
    for case, count in cases:
        samples = {'stock': [], 'source': []}
        for i in range(count):
            if case == 'edit':
                source = entry(work, workload, 100 + i, base)
            if case == 'cold':
                cache = work / f'cache-{i}'
                cache.mkdir()
            pair = {}
            for mode in (reversed(samples) if i % 2 else samples):
                folder = work / f'{case}-{i}-{mode}'
                env = dict(base)
                if not check or mode == 'stock':
                    env['XDG_CACHE_HOME'] = str(cache / mode)
                if mode == 'stock':
                    env.pop('ZIRAN_WEB_ENGINE', None)
                    env.update(PATH='', ZIRAN_WEB_STOCK=str(packs), HOME=str(work))
                else:
                    env['ZIRAN_WEB_ENGINE'] = 'build'
                if check:
                    command = [COMPILER, 'build', source, '--target', 'web', '-o', folder / 'app']
                    if mode == 'stock':
                        command = [tracer, '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                                   '-o', trace, *command]
                    subprocess.run(command, env=env, stdout=subprocess.DEVNULL, check=True)
                    if mode == 'stock':
                        events = trace.read_text().splitlines()
                        assert len(events) == 1 and 'execve(' in events[0], events[:6]
                else:
                    samples[mode].append(build(source, folder, env))
                pair[mode] = {f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in folder.iterdir()}
            assert pair['stock'] == pair['source'] and len(pair['stock']) == (6 if workload == 'avif' else 5), pair
            image = pair['stock']['app-web.zx']
            if previous:
                assert (previous != image) == (case == 'edit')
            previous = image
            if check:
                verify_page(work / f'{case}-{i}-stock', workload, 100 + i if case == 'edit' else 42, base)
                print('PASS', workload, case, 'identical artifacts, one offline exec, no connections, Chromium', flush=True)
                continue
            if i == 0:
                files = [f.read_bytes() for f in folder.iterdir()]
                size = sum(map(len, files))
                compressed = sum(len(gzip.compress(data, mtime=0)) for data in files)
        if check:
            continue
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
    parser.add_argument('workload', choices=['console', 'view', *PYTHON, 'http', 'avif'])
    parser.add_argument('--check', action='store_true', help='Check parity across an edit without timing or fresh source caches')
    parser.add_argument('--cold', type=int, default=5)
    parser.add_argument('--rounds', type=int, default=20)
    args = parser.parse_args()
    if min(args.cold, args.rounds) < 1:
        parser.error('sample counts must be positive')
    with tempfile.TemporaryDirectory(prefix='web-stock-bench-') as tmp:
        measure(Path(tmp), args.packs.resolve(), args.workload, args.cold, args.rounds, args.check)


if __name__ == '__main__':
    main()
