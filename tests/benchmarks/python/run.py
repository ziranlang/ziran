"""Measure fresh processes for the same headless Python sources on Linux."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import runpy
import shutil
import statistics
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
# Use the same tier checks as the graphical comparison without starting Tk.
shared = runpy.run_path(str(HERE.parent / 'tk/run.py'))
digest = shared['digest']
execution_counts = shared['execution_counts']
CASES = {'batches': 'Nested loops', 'selection': 'Filtered list',
         'reduction': 'Generator sum', 'frequencies': 'Word counts', 'text': 'Text records',
         'methods': 'Object methods'}


def measure(cmd, expected, profile=None):
    env = os.environ.copy()
    if profile:
        env['ZIRAN_EXECUTION_PROFILE'] = str(profile)
        env['ZIRAN_HEAP_PROFILE'] = str(profile.with_suffix('.heap.json'))
    start = time.perf_counter_ns()
    output = subprocess.check_output(cmd, env=env, timeout=90)
    elapsed = time.perf_counter_ns() - start
    if output != expected:
        raise RuntimeError(f'{cmd} produced {output[:120]!r}, expected {expected[:120]!r}')
    return elapsed / 1_000_000


def compare(name, work, runs):
    work.mkdir()
    source = Path(shutil.copy2(HERE / (name + '.py'), work))
    compiler, runner = work.parent / 'ziran-compile', work.parent / 'ziran-run'
    commands = {'CPython': [sys.executable, '-I', source]}
    expected = subprocess.check_output(commands['CPython'], timeout=90)
    if not expected.strip():
        raise RuntimeError(f'Empty reference output for {name}')
    for target, tier in [('zx', 'ZX02'), ('zx03', 'ZX03')]:
        image = work / (tier + '.zx')
        subprocess.run([compiler, 'build', source, '--target', target, '-o', image],
                       check=True, stdout=subprocess.DEVNULL)
        with image.open('rb') as stream:
            if stream.read(4) != tier.encode():
                raise RuntimeError(f'Incorrect image format for {tier}')
        commands[tier] = [runner, image]
    image = work / 'ZX03.zx'
    package = work / 'native'
    subprocess.run([compiler, 'package', image, '-o', package],
                   check=True, stdout=subprocess.DEVNULL)
    commands['ZX03 AOT'] = [package / 'ziran-run', '--config', package / 'launch.json']
    if digest(package / image.name) != digest(image) or digest(package / runner.name) != digest(runner):
        raise RuntimeError('Packaged image or runner differs from direct execution')
    artifacts = [p for p in work.rglob('*') if p.is_file()]

    def hashes():
        return {str(p.relative_to(work)): digest(p) for p in sorted(artifacts)}

    before = hashes()
    execution = {}
    for tier in ('ZX02', 'ZX03', 'ZX03 AOT'):
        profile = work / (tier + '.tsv')
        measure(commands[tier], expected, profile)
        execution[tier] = execution_counts(profile, tier == 'ZX03 AOT')
        execution[tier]['heap'] = json.loads(profile.with_suffix('.heap.json').read_text())
    samples = {tier: [] for tier in commands}
    order = list(commands)
    for _ in range(runs):
        for tier in order:
            samples[tier].append(measure(commands[tier], expected))
        order = order[1:] + order[:1]
    if before != hashes() or digest(source) != digest(HERE / source.name):
        raise RuntimeError('Benchmark inputs changed')
    medians = {k: statistics.median(v) for k, v in samples.items()}
    print(name, {k: round(v, 2) for k, v in medians.items()}, flush=True)
    return dict(label=CASES[name], artifacts=before, stdout_sha256=hashlib.sha256(expected).hexdigest(),
                execution=execution, samples_ms=samples, medians_ms=medians)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runs', type=int, default=8)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.runs < 1:
        parser.error('Use at least one repetition')
    output = args.output.resolve()
    os.chdir(ROOT)
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                'ZIRAN_EXECUTION_PROFILE', 'ZIRAN_CPU_PROFILE', 'ZIRAN_HEAP_PROFILE'):
        os.environ.pop(key, None)
    os.environ.update(ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(ROOT / 'build'))
    subprocess.run(['make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run', 'build/zx2c'], check=True)
    with tempfile.TemporaryDirectory(prefix='zx-python-') as directory:
        work = Path(directory)
        binaries = [Path(shutil.copy2(ROOT / 'build' / name, work))
                    for name in ('ziran-compile', 'ziran-run')]
        inputs = {p.name: p for p in binaries}
        inputs.update({'CPython': Path(sys.executable), 'python/run.py': HERE / 'run.py',
                       'tk/run.py': HERE.parent / 'tk/run.py',
                       **{name + '.py': HERE / (name + '.py') for name in CASES}})
        tools = {k: digest(p) for k, p in inputs.items()}
        cases = {name: compare(name, work / name, args.runs) for name in CASES}
        if tools != {k: digest(p) for k, p in inputs.items()}:
            raise RuntimeError('Benchmark inputs or tools changed during measurement')
        report = dict(measured=datetime.now(timezone.utc).isoformat(), system=platform.system(),
                      machine=platform.machine(), python=platform.python_version(), runs=args.runs,
                      tools=tools, cases=cases)
    output.write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
