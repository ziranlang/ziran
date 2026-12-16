"""Measure checked ZX04 AOT and cleverWASM JIT export calls on one Linux CPU."""
import argparse
import csv
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import platform
import statistics
import struct
import subprocess
from time import monotonic_ns

from build import digest

PAIRS, WARMUPS, SAMPLES = 4, 3, 5
TIMEOUT = 15
CLEVER = 'cbfb4f91e87743de56dfb0b502912af7e0beee0c'
CORPUS = '3756a7903f2264a7c1895a33ae2d6ef412fa23b8'


def checkpoint(path, data):
    temp = path.with_suffix('.tmp')
    temp.write_text(json.dumps(data))
    temp.replace(path)


def sample(command, expected, env):
    try:
        start = monotonic_ns()
        proc = subprocess.run(command, env=env, timeout=TIMEOUT, capture_output=True)
        elapsed = monotonic_ns() - start
    except subprocess.TimeoutExpired:
        return {'error': f'Exceeded {TIMEOUT} s per process'}
    if proc.returncode:
        if Path(command[0]).name == 'clever-jit':
            errors = {2: 'Load or JIT failure', 3: 'Incomplete native compilation', 4: 'Invalid export result'}
            if proc.returncode in errors:
                return {'error': errors[proc.returncode]}
        return {'error': f'Process exit {proc.returncode}'}
    try:
        calls = [json.loads(line) for line in proc.stdout.splitlines()]
        if len(calls) != WARMUPS + SAMPLES:
            raise ValueError
        for call in calls:
            if type(call['value']) is not int or call['value'] != expected:
                return {'error': f"Expected {expected}, received {call['value']}"}
            if type(call['ns']) is not int or call['ns'] <= 0:
                raise ValueError
    except (KeyError, TypeError, ValueError):
        return {'error': 'Invalid sample data'}
    # The first export is cold within this process. Keep all warmups out of the score.
    return {'warmup_ms': [r['ns'] / 1e6 for r in calls[:WARMUPS]],
            'ms': [r['ns'] / 1e6 for r in calls[WARMUPS:]], 'process_ms': elapsed / 1e6}


def profile(runner, app, expected, env):
    output = app.parent / 'entries.tsv'
    output.unlink(missing_ok=True)
    result = sample([runner, '--config', app / 'launch.json'], expected,
                    dict(env, ZIRAN_EXECUTION_PROFILE=str(output)))
    if 'error' in result:
        return result
    if not output.exists():
        return {'error': 'Missing execution counters'}
    with output.open() as stream:
        entries = list(csv.DictReader(stream, delimiter='\t'))
    counts = {key: sum(int(row[key]) for row in entries) for key in ['interpreted', 'compiled']}
    if counts['interpreted'] or not counts['compiled']:
        return {'error': 'Execution was not fully compiled'}
    counts['compiled_bodies'] = sum(row['function_id'] != 'loaded' and int(row['compiled']) > 0
                                    for row in entries)
    if not counts['compiled_bodies']:
        return {'error': 'No compiled guest body'}
    return counts


def check(work, case, index, env):
    folder = work / 'zx' / str(index)
    build = json.loads((folder / 'build.json').read_text())
    if 'error' not in build:
        # Check the actual launch image before assigning a version to this run.
        app = folder / 'app'
        launch = json.loads((app / 'launch.json').read_text())
        image = app / launch['image']
        with image.open('rb') as stream:
            header = stream.read(16)
        sha256 = digest(image)
        if (header != struct.pack('<4sIII', b'ZX04', 4, build['image_bytes'], 0)
                or image.stat().st_size != build['image_bytes'] or sha256 != digest(folder / 'bench.zx')):
            raise ValueError('Unexpected packaged image for ' + case['id'])
        build.update(image_sha256=sha256, aot_sha256=digest(app / launch['aot']))
        build.update(profile(work / 'ziran-run', app, int(case['expected'][0]) & 0xffffffff, env))
    checkpoint(folder / 'validation.json', build)
    print('Validation', index, case['id'], build.get('error', 'compiled'), flush=True)
    return build


def measure(work, case, index, env, build):
    runner = work / 'ziran-run'
    folder = work / 'zx' / str(index)
    app = folder / 'app'
    wasm = work / case['wasm']
    expected = int(case['expected'][0]) & 0xffffffff
    imported = int(case['id'] == 'calls/wasm-to-host')
    commands = {
        'clever': [work / 'clever-jit', wasm, case['export'], str(WARMUPS + SAMPLES),
                   str(imported), *map(str, case['args'])],
        'zx': [runner, '--config', app / 'launch.json']}
    row = dict(id=case['id'], group=case['family'], name=case['id'].split('/', 1)[1],
               work=case.get('category', 'Core benchmark'), sha256=case['sha256'],
               export=case['export'], args=case['args'], expected=expected,
               build=build, zx=[], clever=[])
    for pair in range(PAIRS):
        for key in (['zx', 'clever'] if (pair + index) % 2 == 0 else ['clever', 'zx']):
            if key == 'zx' and 'error' in build:
                continue
            row[key].append(sample(commands[key], expected, env))
    return row


def main(work, output, cpu):
    env = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_')}
    cases = json.loads((work / 'cases.json').read_text())
    if len(cases) != 162 or len({row['id'] for row in cases}) != len(cases):
        raise ValueError('Incomplete corpus')
    for case in cases:
        if (digest(work / case['wasm']) != case['sha256'] or len(case['expected']) != 1
                or len(case['args']) > 1):
            raise ValueError(case['id'])
    report = dict(schema=1, platform={'id': 'linux', 'execution': 'native'},
                  cpu=next(line.split(':')[1].strip() for line in Path('/proc/cpuinfo').read_text().splitlines()
                           if line.startswith('model name')), affinity=cpu, system=platform.platform(),
                  ziran=json.loads((work / 'revision.json').read_text()),
                  clever=CLEVER, corpus=CORPUS, host_sha256=digest(work / 'clever-jit'),
                  pairs=PAIRS, warmups=WARMUPS, samples=SAMPLES, timeout=TIMEOUT, workloads=[])
    for key in ['runner', 'compiler']:
        binary = 'ziran-run' if key == 'runner' else 'ziran-compile'
        if report['ziran'][key] != digest(work / binary):
            raise ValueError(binary + ' changed after build')
    with ThreadPoolExecutor(max_workers=int(os.environ.get('JOBS', '1'))) as pool:
        profiles = list(pool.map(lambda i: check(work, cases[i], i, env), range(len(cases))))
    if not any('compiled' in profile for profile in profiles):
        raise ValueError('No validated ZX04 package')
    report['ziran']['format'] = 'ZX04'
    os.sched_setaffinity(0, {cpu})
    ratios = []
    for index, case in enumerate(cases):
        row = measure(work, case, index, env, profiles[index])
        report['workloads'].append(row)
        medians = {}
        for key in ['zx', 'clever']:
            times = [v for batch in row[key] for v in batch.get('ms', [])]
            if len(times) == PAIRS * SAMPLES:
                medians[key] = statistics.median(times)
        if len(medians) == 2:
            ratios.append(medians['zx'] / medians['clever'])
        print(index, case['id'], medians, row['build'].get('error', ''), flush=True)
        checkpoint(work / 'progress.json', report)
    report['measured'] = datetime.now(timezone.utc).isoformat(timespec='seconds')
    staging = output.with_suffix('.tmp')
    staging.write_text(json.dumps(report, indent=2) + '\n')
    staging.replace(output)
    if ratios:
        print('Comparable', len(ratios), 'ZX / cleverWASM geomean', statistics.geometric_mean(ratios))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('work', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--cpu', type=int, default=max(os.sched_getaffinity(0)))
    args = parser.parse_args()
    main(args.work.resolve(), args.output, args.cpu)
