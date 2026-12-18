"""Measure fresh processes for the same headless Python sources on Linux."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import runpy
import shutil
import statistics
import struct
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
# Use the same tier checks as the graphical comparison without starting Tk.
shared = runpy.run_path(str(HERE.parent / 'tk/run.py'))
build_image = shared['build_image']
digest = shared['digest']
execution_counts = shared['execution_counts']
CASES = {'batches': 'Nested loops', 'selection': 'Filtered list',
         'reduction': 'Generator sum', 'frequencies': 'Word counts', 'text': 'Text records',
         'methods': 'Object methods'}


def measure(cmd, expected, profile=None, cache=None, jit=False):
    env = os.environ.copy()
    if cache:
        env['XDG_CACHE_HOME'] = str(cache)
    if profile:
        env['ZIRAN_EXECUTION_PROFILE'] = str(profile)
        env['ZIRAN_HEAP_PROFILE'] = str(profile.with_suffix('.heap.json'))
    if jit:
        env['ZIRAN_ZX01_JIT'] = 'profile' if profile else '1'
    start = time.perf_counter_ns()
    result = subprocess.run(cmd, env=env, stdout=subprocess.PIPE, timeout=90, check=True,
                            stderr=subprocess.PIPE if jit and profile else None)
    elapsed = time.perf_counter_ns() - start
    output = result.stdout
    if jit and profile:
        match = re.fullmatch(rb'ZX01 LLVM JIT attempts=(\d+) compiled=(\d+) bytes=(\d+) '
                             rb'compile_ns=(\d+) entries=(\d+) iterations=(\d+)\n', result.stderr)
        if not match:
            raise RuntimeError(f'Invalid JIT profile: {result.stderr[:180]!r}')
        keys = ('attempts', 'compiled', 'bytes', 'compile_ns', 'entries', 'iterations')
        profile.with_suffix('.jit.json').write_text(json.dumps(dict(zip(keys, map(int, match.groups())))))
    if output != expected:
        raise RuntimeError(f'{cmd} produced {output[:120]!r}, expected {expected[:120]!r}')
    return elapsed / 1_000_000


def cached_image(path):
    """Read the checked image after the cache digest and dependency manifest."""
    data = path.read_bytes()
    if len(data) < 128 or not re.fullmatch(rb'[0-9a-f]{128}', data[:128]):
        raise RuntimeError('Invalid Python cache envelope')
    payload = data[128:]
    if hashlib.sha256(payload).hexdigest().encode() != data[64:128]:
        raise RuntimeError('Python cache checksum mismatch')
    offset = 0
    if payload.startswith(b'PY04'):
        offset = 4
        while offset < len(payload) and payload[offset]:
            end = payload.find(b'\0', offset)
            if end < 0 or not re.fullmatch(rb'[0-9a-f]{64}', payload[end + 1:end + 65]):
                raise RuntimeError('Invalid Python cache dependency')
            offset = end + 65
        offset += 1
    image = payload[offset:]
    magic, revision, size, flags = struct.unpack('<4sIII', image[:16])
    if magic != b'ZX01' or revision not in (1, 2) or size != len(image) or flags != 0:
        raise RuntimeError('Invalid cached ZX01 header')
    return image


def compare(name, work, runs, jit):
    work.mkdir()
    source = Path(shutil.copy2(HERE / (name + '.py'), work))
    compiler, runner = work.parent / 'ziran-compile', work.parent / 'ziran-run'
    commands = {'CPython': [sys.executable, '-I', source]}
    expected = subprocess.check_output(commands['CPython'], timeout=90)
    if not expected.strip():
        raise RuntimeError(f'Empty reference output for {name}')
    image = build_image(compiler, source, work)
    commands['ZX01'] = [runner, image]
    if jit:
        commands['ZX01 JIT'] = commands['ZX01']
    package = work / 'native'
    subprocess.run([compiler, 'package', image, '-o', package],
                   check=True, stdout=subprocess.DEVNULL)
    commands['ZX01 AOT'] = [package / 'ziran-run', '--config', package / 'launch.json']
    if digest(package / image.name) != digest(image) or digest(package / runner.name) != digest(runner):
        raise RuntimeError('Packaged image or runner differs from direct execution')
    artifacts = [p for p in work.rglob('*') if p.is_file()]

    def hashes():
        return {str(p.relative_to(work)): digest(p) for p in sorted(artifacts)}

    # Measure the checkout launcher as users call it, including its build checks.
    # Each first run gets a new cache. Repeated runs retain only compiler data,
    # never a running process. Check both the syntax and the linked image.
    source_cmd = [ROOT / 'ziran', 'run', source]
    commands['ZX01 first'] = commands['ZX01 repeat'] = source_cmd
    if jit:
        commands['ZX01 JIT first'] = commands['ZX01 JIT repeat'] = source_cmd
    warm = work.parent / (name + '-warm')
    measure(source_cmd, expected, cache=warm)
    syntax, = warm.glob('ziran/projects/*/compiler/python/*')
    linked, = warm.glob('ziran/projects/*/compiler/zx01/*')
    stamps = {path: path.stat().st_ctime_ns for path in (syntax, linked)}
    saved = image.read_bytes()
    if cached_image(linked) != saved:
        raise RuntimeError('Cached ZX01 image differs from the saved image')

    def launch(tier, index, profile=None):
        cache = None
        if tier.endswith(' first'):
            cache = work.parent / f'{name}-{tier}-{index}'
            if cache.exists():
                raise RuntimeError('First-run cache already exists')
        elif tier.endswith(' repeat'):
            cache = warm
        elapsed = measure(commands[tier], expected, profile, cache, tier.startswith('ZX01 JIT'))
        if cache:
            for entry, stamp in stamps.items():
                if (not (cache / entry.relative_to(warm)).is_file() or
                        entry.stat().st_ctime_ns != stamp):
                    raise RuntimeError('Unexpected Python compiler cache state')
            if cached_image(cache / linked.relative_to(warm)) != saved:
                raise RuntimeError('Source run cached a different ZX01 image')
        return elapsed

    before = hashes()
    execution = {}
    for tier in commands:
        if tier == 'CPython':
            continue
        profile = work / (tier + '.tsv')
        launch(tier, "profile", profile)
        execution[tier] = execution_counts(profile, tier == 'ZX01 AOT')
        execution[tier]['heap'] = json.loads(profile.with_suffix('.heap.json').read_text())
        if tier.startswith('ZX01 JIT'):
            execution[tier]['jit'] = json.loads(profile.with_suffix('.jit.json').read_text())
    samples = {tier: [] for tier in commands}
    order = list(commands)
    for index in range(runs):
        for tier in order:
            samples[tier].append(launch(tier, index))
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
    parser.add_argument('--jit', action='store_true', help='Measure the Linux LLVM loop JIT')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.runs < 1:
        parser.error('Use at least one repetition')
    output = args.output.resolve()
    os.chdir(ROOT)
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                'ZIRAN_EXECUTION_PROFILE', 'ZIRAN_CPU_PROFILE', 'ZIRAN_HEAP_PROFILE',
                'ZIRAN_ZX01_JIT', 'ZIRAN_ZX01_LLVM', 'ZIRAN_ZX01_TRAIN', 'ZIRAN_ZX01_PROFILE'):
        os.environ.pop(key, None)
    os.environ.update(ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(ROOT / 'build'))
    subprocess.run(['make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run'], check=True)
    if args.jit:
        subprocess.run(['make', '-s', '-j1', 'build/libzxguest.so'], check=True)
        os.environ['ZIRAN_ZX01_LLVM'] = str(ROOT / 'build/libzxguest.so')
    with tempfile.TemporaryDirectory(prefix='zx-python-') as directory:
        work = Path(directory)
        binaries = [Path(shutil.copy2(ROOT / 'build' / name, work))
                    for name in ('ziran-compile', 'ziran-run')]
        inputs = {p.name: p for p in binaries}
        inputs.update({'ziran': ROOT / 'ziran', 'Makefile': ROOT / 'Makefile',
                       'CPython': Path(sys.executable), 'python/run.py': HERE / 'run.py',
                       'tk/run.py': HERE.parent / 'tk/run.py',
                       **{name + '.py': HERE / (name + '.py') for name in CASES}})
        if args.jit:
            inputs['libzxguest.so'] = ROOT / 'build/libzxguest.so'
        tools = {k: digest(p) for k, p in inputs.items()}
        cases = {name: compare(name, work / name, args.runs, args.jit) for name in CASES}
        if (tools != {k: digest(p) for k, p in inputs.items()} or
                any(digest(ROOT / 'build' / p.name) != tools[p.name] for p in binaries)):
            raise RuntimeError('Benchmark inputs or tools changed during measurement')
        report = dict(measured=datetime.now(timezone.utc).isoformat(), system=platform.system(),
                      machine=platform.machine(), python=platform.python_version(), runs=args.runs,
                      tools=tools, cases=cases)
    output.write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
