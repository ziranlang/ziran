"""Measure checked ZX03 AOT and cleverWASM JIT export calls on one Linux CPU."""
import argparse
import csv
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess

from build import digest

PAIRS, WARMUPS, SAMPLES = 4, 3, 5
TIMEOUT = 15
CLEVER = 'cbfb4f91e87743de56dfb0b502912af7e0beee0c'
CORPUS = '3756a7903f2264a7c1895a33ae2d6ef412fa23b8'


def sample(command, expected, env):
    try:
        proc = subprocess.run(command, env=env, timeout=TIMEOUT, capture_output=True)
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
            if call['value'] != expected:
                return {'error': f"Expected {expected}, received {call['value']}"}
            if type(call['ns']) is not int or call['ns'] <= 0:
                raise ValueError
    except (KeyError, TypeError, ValueError):
        return {'error': 'Invalid sample data'}
    return {'ms': [r['ns'] / 1e6 for r in calls[WARMUPS:]]}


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
    return counts


def check(work, case, index, env):
    folder = work / 'zx' / str(index)
    build = json.loads((folder / 'build.json').read_text())
    if 'error' not in build:
        build.update(profile(work / 'ziran-run', folder / 'app', int(case['expected'][0]) & 0xffffffff, env))
    print('Validation', index, case['id'], build.get('error', 'compiled'), flush=True)
    return build


def measure(work, case, index, env, build):
    runner = work / 'ziran-run'
    folder = work / 'zx' / str(index)
    app = folder / 'app'
    wasm = work / case['wasm']
    if digest(wasm) != case['sha256'] or len(case['expected']) != 1 or len(case['args']) > 1:
        raise ValueError(case['id'])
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
    report = dict(schema=1, platform={'id': 'linux', 'execution': 'native'},
                  cpu=next(line.split(':')[1].strip() for line in Path('/proc/cpuinfo').read_text().splitlines()
                           if line.startswith('model name')), affinity=cpu, system=platform.platform(),
                  ziran=json.loads((work / 'revision.json').read_text()),
                  clever=CLEVER, corpus=CORPUS, host_sha256=digest(work / 'clever-jit'),
                  pairs=PAIRS, warmups=WARMUPS, samples=SAMPLES, timeout=TIMEOUT, workloads=[])
    if report['ziran']['runner'] != digest(work / 'ziran-run'):
        raise ValueError('Runner changed after build')
    with ThreadPoolExecutor(max_workers=int(os.environ.get('JOBS', '1'))) as pool:
        profiles = list(pool.map(lambda i: check(work, cases[i], i, env), range(len(cases))))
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
        (work / 'progress.json').write_text(json.dumps(report))
    report['measured'] = datetime.now(timezone.utc).isoformat(timespec='seconds')
    output.write_text(json.dumps(report, indent=2) + '\n')
    if ratios:
        print('Comparable', len(ratios), 'ZX / cleverWASM geomean', statistics.geometric_mean(ratios))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('work', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--cpu', type=int, default=max(os.sched_getaffinity(0)))
    args = parser.parse_args()
    main(args.work.resolve(), args.output, args.cpu)
