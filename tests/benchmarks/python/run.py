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


def measure(cmd, expected, profile=None, jit=False):
    env = os.environ.copy()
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
    if not shared['valid_image_header'](image[:16], len(image)):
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
    # Each first run gets the source in a new folder. Repeated runs retain only what the
    # build folder beside the source keeps, never a running process.
    sources = ['ZX01 first', 'ZX01 repeat']
    if jit:
        sources += ['ZX01 JIT first', 'ZX01 JIT repeat']
    for tier in sources:
        commands[tier] = [ROOT / 'ziran', 'run']
    saved = image.read_bytes()

    def kept(folder):
        """The syntax and the linked image, which stay for the next run."""
        parts = folder / 'build/parts'
        linked = parts / 'run' / source.name / 'program.zx'
        if cached_image(linked) != saved:
            raise RuntimeError('The kept ZX01 image differs from the saved image')
        return {path: path.stat().st_ctime_ns for path in (parts / 'python' / source.name, linked)}

    warm = work.parent / (name + '-warm')
    warm.mkdir()
    shutil.copy2(source, warm)
    measure([*commands['ZX01 repeat'], warm / source.name], expected)
    stamps = kept(warm)

    def launch(tier, index, profile=None):
        command, folder = commands[tier], None
        if tier.endswith(' first'):
            folder = work.parent / f'{name}-{tier}-{index}'
            folder.mkdir()
            shutil.copy2(source, folder)
        elif tier.endswith(' repeat'):
            folder = warm
        if folder:
            command = [*command, folder / source.name]
        elapsed = measure(command, expected, profile, tier.startswith('ZX01 JIT'))
        if folder:
            kept(folder)
            if kept(warm) != stamps:
                raise RuntimeError('A repeated run built again')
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
