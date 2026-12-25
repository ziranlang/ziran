"""Compare one real Tk application under CPython and saved ZX images on Xvfb."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import resource
import shlex
import shutil
import statistics
import struct
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[3]
SOURCE = Path(__file__).with_name('counter.py').resolve()
RUNNER = ROOT / 'build/ziran-run'
EXPECTED = 'Frame 120 20 66 480 320'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def valid_image_header(header, length):
    if len(header) != 16:
        return False
    magic, revision, size, flags = struct.unpack('<4sIII', header)
    # ZX01 requires compact instructions, blocks and text. Parents and Lines are optional.
    return (magic == b'ZX01' and revision in (1, 2) and size == length
            and flags & ~(16 | 32) == 7)


def build_image(compiler, source, work):
    image = work / 'ZX01.zx'
    subprocess.run([compiler, 'build', source, '--target', 'zx', '-o', image],
                   stdout=subprocess.DEVNULL, check=True)
    with image.open('rb') as stream:
        header = stream.read(16)
    if not valid_image_header(header, image.stat().st_size):
        raise RuntimeError(f'Invalid ZX01 header for {source}')
    return image


def measure(command, snapshot=False, profile=None):
    env = os.environ.copy()
    env.pop('ZIRAN_EXECUTION_PROFILE', None)
    env.pop('ZIRAN_CPU_PROFILE', None)
    env.pop('ZIRAN_HEAP_PROFILE', None)
    if profile is not None:
        env['ZIRAN_EXECUTION_PROFILE'] = str(profile)
        env['ZIRAN_HEAP_PROFILE'] = str(profile.with_suffix('.heap.json'))
    env.pop('ZIRAN_TK_SNAPSHOT', None)
    if snapshot:
        env['ZIRAN_TK_SNAPSHOT'] = '1'
    # Each timed launch is the sole child reaped here. The separate pixel
    # validation launches helper processes and never contributes a CPU sample.
    before = resource.getrusage(resource.RUSAGE_CHILDREN)
    start = time.time_ns() // 1000
    with subprocess.Popen(command, stdout=subprocess.PIPE, text=True, env=env) as process:
        try:
            if snapshot:
                # Read only the benchmark window on the private Xvfb server.
                deadline = time.monotonic() + 10
                while time.monotonic() < deadline and process.poll() is None:
                    windows = subprocess.check_output(['xwininfo', '-root', '-tree'], text=True)
                    if '"Tk validation ready"' in windows:
                        break
                    time.sleep(.025)
                else:
                    raise RuntimeError('No completed benchmark window')
                pixels = subprocess.check_output(['import', '-window', 'Tk validation ready',
                                                  '-depth', '8', 'rgb:-'], timeout=5)
                if len(pixels) != 480 * 320 * 3 or len(set(pixels)) < 32:
                    raise RuntimeError('Incorrect window size or empty rendering')
            output = process.communicate(timeout=20)[0]
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
    end = time.time_ns() // 1000
    lines = output.splitlines()
    if process.returncode or len(lines) != 2 or lines[1] != EXPECTED:
        raise RuntimeError(f'{command} failed validation: {output[:300]}')
    if snapshot:
        return hashlib.sha256(pixels).hexdigest()
    after = resource.getrusage(resource.RUSAGE_CHILDREN)
    cpu = (after.ru_utime - before.ru_utime) + (after.ru_stime - before.ru_stime)
    if cpu <= 0:
        raise RuntimeError('Missing application CPU usage')
    ready, updates = map(int, lines[0].split())
    if not start < ready < ready + updates <= end:
        raise RuntimeError('Clock changed or invalid timing')
    return {'first_window_ms': (ready - start) / 1000, 'updates_ms': updates / 1000,
            'launch_to_exit_ms': (end - start) / 1000, 'process_cpu_ms': round(cpu * 1000, 3)}


def execution_counts(path, compiled):
    header, *rows = path.read_text().splitlines()
    if header != 'function_id\tinterpreted\tcompiled':
        raise RuntimeError('Invalid ZX execution profile')
    totals = [0, 0]
    for row in rows:
        _, interpreted, native = row.split('\t')
        totals[0] += int(interpreted)
        totals[1] += int(native)
    if totals[int(compiled)] <= 0 or totals[int(not compiled)] != 0:
        raise RuntimeError(f'Unexpected ZX execution tier for {path.name}: {totals}')
    return dict(interpreted=totals[0], compiled=totals[1])


def run(work, runs):
    import Cython
    import tkinter
    subprocess.run(['make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run'], check=True)
    # Other builds may replace the stable executables between timed samples.
    compiler = Path(shutil.copy2(ROOT / 'build/ziran-compile', work))
    runner = Path(shutil.copy2(RUNNER, work))
    commands = {'CPython': [sys.executable, '-I', str(SOURCE)]}
    generated = work / 'counter.c'
    cython = work / 'counter-cython'
    subprocess.run([sys.executable, '-I', '-m', 'cython', '-3', '--embed', '-o', generated, SOURCE], check=True)
    flags = subprocess.check_output(['python3-config', '--embed', '--cflags', '--ldflags'], text=True)
    subprocess.run(['cc', generated, '-o', cython, *shlex.split(flags)], check=True)
    commands['Cython'] = [str(cython)]
    image = build_image(compiler, SOURCE, work)
    commands['ZX01'] = [str(runner), str(image)]
    artifacts = [SOURCE, runner, compiler, cython, image]
    package = work / 'native'
    subprocess.run([compiler, 'package', image, '-o', package],
                   check=True, stdout=subprocess.DEVNULL)
    if (digest(package / image.name) != digest(image) or
            digest(package / 'ziran-run') != digest(runner)):
        raise RuntimeError('ZX01 package changed the image or runner')
    commands['ZX01 AOT'] = [str(package / 'ziran-run'), '--config', str(package / 'launch.json')]
    artifacts.extend(p for p in package.rglob('*') if p.is_file())

    def hashes():
        return {str(p.relative_to(work)) if p != SOURCE else p.name: digest(p) for p in artifacts}

    before = hashes()
    frames, execution = {}, {}
    for name, cmd in commands.items():
        profile = work / (name + '.tsv') if name.startswith('ZX') else None
        frames[name] = measure(cmd, True, profile)
        if profile:
            execution[name] = execution_counts(profile, name == 'ZX01 AOT')
            execution[name]['heap'] = json.loads(profile.with_suffix('.heap.json').read_text())
    if len(set(frames.values())) != 1:
        raise RuntimeError(f'Rendered pixels differ: {frames}')
    samples = {name: [] for name in commands}
    names = list(commands)
    for iteration in range(runs):
        for name in names:
            samples[name].append(measure(commands[name]))
        names = names[1:] + names[:1]
    if hashes() != before:
        raise RuntimeError('Benchmark inputs changed during measurement')
    medians = {name: {key: statistics.median(row[key] for row in rows) for key in rows[0]}
               for name, rows in samples.items()}
    window = tkinter.Tk()
    tk_version = window.tk.call('package', 'provide', 'Tk')
    window.destroy()
    return dict(measured=datetime.now(timezone.utc).isoformat(), python=platform.python_version(),
                tk=tk_version, cython=Cython.__version__, platform=platform.machine(),
                source=before, pixels=frames, execution=execution, samples=samples, medians=medians)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runs', type=int, default=9)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.runs < 1:
        parser.error('Use at least one timed repetition')
    if args.output:
        args.output = args.output.resolve()
    os.chdir(ROOT)
    # Always create a new private display, including when invoked inside another X session.
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                'ZIRAN_ZX01_JIT', 'ZIRAN_ZX01_TRAIN', 'ZIRAN_ZX01_PROFILE'):
        os.environ.pop(key, None)
    os.environ['HARMONY_DESKTOP_RECOVERY'] = '0'
    os.environ['ZIRAN_ROOT'] = str(ROOT)
    os.environ['BUILD_DIR'] = str(ROOT / 'build')
    with tempfile.TemporaryDirectory(prefix='ziran-tk-') as directory:
        code = ('import runpy,sys,json,pathlib; m=runpy.run_path(sys.argv[1]); '
                'print(json.dumps(m["run"](pathlib.Path(sys.argv[2]), int(sys.argv[3]))))')
        data = json.loads(subprocess.check_output([ROOT / 'tools/private-display', '-s', '-screen 0 1280x900x24 -noreset',
                          sys.executable, '-I', '-c', code, str(Path(__file__).resolve()), directory,
                          str(args.runs)], text=True))
    if args.output:
        args.output.write_text(json.dumps(data, indent=2) + '\n')
    print(json.dumps(data['medians'], indent=2))
