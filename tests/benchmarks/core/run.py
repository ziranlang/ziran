"""Direct checks and fresh-process comparisons through clients of shared modules."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import runpy
from statistics import median
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import core_modules

shared = runpy.run_path(str(HERE.parent / 'tk/run.py'))
BASELINE = ROOT / 'website/site/assets/core-results.json'
RUNS = 9
BUILD = ROOT / 'build'
TOOLS = [BUILD / name for name in ('ziran-compile', 'ziran-run', 'zx-modules.so')]


digest = shared['digest']


def output(*cmd, **kw):
    return subprocess.check_output(cmd, timeout=120, **kw)


def direct(work):
    cc = ROOT / 'tests/standalone-cc'
    output(cc, '-O2', '-std=c99', '-Wall', '-Wextra', '-Werror', '-Imodules', HERE / 'direct.c',
           'modules/zip/deflate.c', '-lm', '-o', work / 'direct')
    if output(work / 'direct').decode().strip() != hashlib.sha512(b'abc').hexdigest():
        raise ValueError('SHA-512 vector failed')
    image = shared['build_image'](BUILD / 'ziran-compile', HERE / 'direct-csv.c', work)
    if json.loads(output(BUILD / 'ziran-run', image)) != [['a', 'b,c', 'd"e'], ['1', '2', '']]:
        raise ValueError('CSV fields differ')
    output(cc, '-O2', HERE.parent / 'modules/peak.c', '-o', work / 'peak')


def sample(cmd, expected, launcher):
    start = time.perf_counter_ns()
    raw = output(launcher, *cmd)
    elapsed = (time.perf_counter_ns() - start) / 1e6
    if not raw.startswith(expected):
        raise ValueError(f'Output mismatch for {cmd}: {raw[:240]!r}')
    peak = json.loads(raw[len(expected):])['peak_rss_kib']
    if peak <= 0:
        raise ValueError('Missing peak RSS')
    return elapsed, peak


def measure(work, name, baseline):
    folder = work / name
    folder.mkdir()
    source = HERE / 'clients' / (name + '.py')
    compiler = BUILD / 'ziran-compile'
    image = shared['build_image'](compiler, source, folder)
    commands = {'zx': [BUILD / 'ziran-run', image]}
    if baseline is None:
        commands['reference'] = [sys.executable, '-I', source]
        expected = output(*commands['reference'])
    else:
        if digest(source) != baseline['source_sha256']:
            raise ValueError(f'New {name} workload requires a new measurement')
        expected = baseline['stdout'].encode()
    if len(expected.splitlines()) != 16:
        raise ValueError(f'Incomplete {name} observations')
    heap, trace = folder / 'heap.json', folder / 'execution.tsv'
    env = dict(os.environ, ZIRAN_HEAP_PROFILE=str(heap), ZIRAN_EXECUTION_PROFILE=str(trace))
    if output(*commands['zx'], env=env) != expected:
        raise ValueError(f'{name} differs from the reference')
    calls = shared['execution_counts'](trace, False)
    samples = {key: [] for key in commands}
    peaks = {key: [] for key in commands}
    order = list(commands)
    for _ in range(RUNS):
        for key in order:
            ms, rss = sample(commands[key], expected, work / 'peak')
            samples[key].append(ms)
            peaks[key].append(rss)
        order.reverse()
    timings = {k: dict(samples_ms=times, peak_rss_kib=max(peaks[k])) for k, times in samples.items()}
    print(f'{name}: {median(samples["zx"]):.2f} ms ZX, {calls["interpreted"]} interpreted calls', flush=True)
    record = dict(timings=timings, heap=json.loads(heap.read_text()), execution=calls,
                  stdout=expected.decode(), image_sha256=digest(image), source_sha256=digest(source))
    if baseline is None:
        (work / (name + '.txt')).write_bytes(expected)
        output(compiler, 'build', image, '--target', 'web', '-o', work / name / 'client')
        record['web'] = {}
        for suffix in ('.html', '.js', '-web.zx'):
            file = folder / ('client' + suffix)
            record['web'][file.name] = digest(file)
        if record['web']['client-web.zx'] != record['image_sha256']:
            raise ValueError(f'Packaged {name} image differs from Linux')
    return record


def compare(old, current):
    # Allocation and call counts are machine-independent work budgets. Wall time
    # has a noise floor and is only compared on matching Linux CPU models.
    errors = []
    for name, row in current['cases'].items():
        base = old['cases'][name]
        for group, metric in [('heap', 'allocated_objects'), ('heap', 'accounted_bytes'),
                              ('execution', 'interpreted')]:
            if row[group][metric] > base[group][metric] * 1.20:
                errors.append(f'{name} {metric}: {base[group][metric]} → {row[group][metric]}')
        if old['cpu'] == current['cpu'] and current['cpu']:
            previous, now = (median(r['timings']['zx']['samples_ms']) for r in (base, row))
            if now > previous * 1.35 + 2:
                errors.append(f'{name} ZX median: {previous:.2f} → {now:.2f} ms')
    if errors:
        raise ValueError('Core regression:\n' + '\n'.join(errors))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--check', action='store_true', help='Check current ZX against recorded results and budgets')
    mode.add_argument('--output', type=Path, help='Measure Linux, reference and Chromium in a new report')
    args = parser.parse_args()
    os.chdir(ROOT)
    manifests = core_modules.catalog()
    core_modules.library_examples(manifests, core_only=not args.check)
    graph = core_modules.inspect(manifests)
    clients = sorted(p.stem for p in (HERE / 'clients').glob('*.py'))
    if set(clients) - graph.keys():
        raise ValueError('Benchmark clients must name registered core modules')
    old = json.loads(BASELINE.read_text()) if args.check else None
    if old and set(clients) != old['cases'].keys():
        raise ValueError('Core benchmark clients differ from the recorded baseline')
    revisions = {key: output('git', '-C', 'modules/' + key, 'rev-parse', 'HEAD').decode().strip() for key in graph}
    cpu = next((line.split(':',1)[1].strip() for line in Path('/proc/cpuinfo').read_text().splitlines()
                if line.startswith('model name')), '')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                'ZIRAN_HEAP_PROFILE', 'ZIRAN_EXECUTION_PROFILE', 'ZIRAN_CPU_PROFILE',
                'ZIRAN_MODULE_PROFILE', 'ZIRAN_ZX01_JIT', 'ZIRAN_ZX01_TRAIN', 'ZIRAN_ZX01_PROFILE'):
        os.environ.pop(key, None)
    os.environ.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT),
                      OPENBLAS_NUM_THREADS='1', OMP_NUM_THREADS='1')
    subprocess.run(['make', '-s', '-j1', *(str(path.relative_to(ROOT)) for path in TOOLS)], check=True)
    with tempfile.TemporaryDirectory(prefix='zx-core-') as temp:
        work = Path(temp)
        # The runner loads native providers relative to its executable.
        before = [digest(path) for path in TOOLS]
        direct(work)
        records = {name: measure(work, name, old['cases'][name] if old else None) for name in clients}
        if [digest(path) for path in TOOLS] != before:
            raise ValueError('Core tools changed during measurement')
        report = dict(cpu=cpu, cases=records)
        if old is not None:
            compare(old, report)
            print('ZX output and work budgets passed.', 'Matched CPU, timing checked.' if cpu and cpu == old['cpu']
                  else 'Different CPU, no wall-time comparison.')
            return
        browser = output('node', HERE / 'browser.mjs', work, *clients).decode().strip()
        if core_modules.inspect() != graph:
            raise ValueError('Module graph changed during measurement')
        for key, revision in revisions.items():
            if output('git', '-C', 'modules/' + key, 'rev-parse', 'HEAD').decode().strip() != revision:
                raise ValueError(f'Module changed during measurement: {key}')
            if output('git', '-C', 'modules/' + key, 'status', '--porcelain'):
                raise ValueError(f'Uncommitted module {key}')
        report.update(measured=datetime.now(timezone.utc).isoformat(), platform=platform.system(),
                      machine=platform.machine(), python=platform.python_version(), browser=browser,
                      numpy=output(sys.executable, '-I', '-c', 'import numpy;print(numpy.__version__)').decode().strip(),
                      graph=graph, revisions=revisions, tools={p.name: digest(p) for p in TOOLS +
                      [ROOT / 'tools/core_modules.py', HERE.parent / 'modules/peak.c',
                       HERE / 'direct.c', HERE / 'direct-csv.c', HERE / 'browser.mjs', HERE / 'run.py']})
        print(f'All {len(records)} images matched in Chromium {browser}.')
        args.output.write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n')


if __name__ == '__main__':
    main()
