"""Compare C99 draw times and pixels with the pinned raylib composition.

Run from the SDK root. Optionally pass a previously compiled text-bench.c
binary (cc -std=c99 -O2 -Imodules/raylib tests/coverage/raylib/text-bench.c -lm).
"""
import os
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile

from reference import extract

HERE = Path(__file__).resolve().parent


def benchmark(work, baseline=None):
    extract(work)
    env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(key, None)
    common = ['cc', '-std=c99', '-O2', HERE / 'text-bench.c']
    subprocess.run([*common, '-DRAYLIB_REFERENCE', '-I', work, work / 'libraylib.a',
                    '-lX11', '-lm', '-ldl', '-pthread', '-o', work / 'reference'], check=True)
    subprocess.run([*common, '-Imodules/raylib', '-lm', '-o', work / 'current'], check=True)
    commands = {'upstream': ['tools/private-display', work / 'reference'],
                'current': [work / 'current']}
    if baseline:
        commands['before'] = [Path(baseline).resolve()]
    times = {}
    hashes = {}
    for trial in range(3):
        order = list(commands)
        for name in order[trial:] + order[:trial]:
            output = subprocess.check_output(commands[name], env=env, text=True, timeout=30)
            for line in output.splitlines():
                angle, alpha, us, digest = line.split()
                key = (angle, alpha)
                if hashes.setdefault(key, digest) != digest:
                    raise ValueError(f'{name} pixel mismatch for {key}: {digest} vs {hashes[key]}')
                times.setdefault((key, name), []).append(float(us))
    if set(hashes) != {('0', '255'), ('0', '160'), ('30', '255')}:
        raise ValueError('Unexpected label cases')
    for key, digest in hashes.items():
        if any(len(times[key, name]) != 15 for name in commands):
            raise ValueError('Incomplete measurement')
        print(key, digest, 'median CPU us/draw',
              {name: median(times[key, name]) for name in commands})


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as directory:
        benchmark(Path(directory), *sys.argv[1:])
