"""Time the complete Tkinter behavior program on independent private displays."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import tempfile
import time


ROOT = Path(__file__).resolve().parents[3]
PROGRAM = 'tests/coverage/tkinter/behavior.py'
INVENTORY = 'tests/coverage/tkinter/inventory.json'
COMPILER = 'build/ziran-compile'
RUNNER = 'build/ziran-run'
DISPLAY = 'tools/private-display'
ADAPTER = 'src/compiler/frontends/python/tk.h'


def digest(path):
    return hashlib.sha256((ROOT / path).read_bytes()).hexdigest()


def observe(command, env, features):
    with tempfile.TemporaryDirectory() as home:
        for filename, content in [('options', '*tkProbe: violet'),
                                  ('.zxclass.tcl', 'set tkProfile class'),
                                  ('.zxbase.tcl', 'set tkProfile base')]:
            (Path(home) / filename).write_text(content + '\n')
        start = time.monotonic_ns()
        result = subprocess.run([DISPLAY, *command], cwd=ROOT, env=dict(env, HOME=home),
                                capture_output=True, timeout=60, check=True, text=True)
        elapsed = time.monotonic_ns() - start
    values = {}
    for line in result.stdout.splitlines():
        name, separator, value = line.partition(' ')
        if not separator or name not in features or name in values:
            raise ValueError(f'Invalid observation {line!r}')
        values[name] = value
    values['Tk.report_callback_exception'] += '\n' + result.stderr
    return values, elapsed


def main(output):
    if platform.python_version() != '3.13.5' or platform.python_implementation() != 'CPython':
        raise RuntimeError('The reference must be CPython 3.13.5')
    env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    for key in ['DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS']:
        env.pop(key, None)
    inputs = {path: digest(path) for path in (PROGRAM, INVENTORY, DISPLAY, COMPILER, RUNNER, ADAPTER)}
    features = {row['id'] for row in json.loads((ROOT / INVENTORY).read_text())['features']}
    with tempfile.TemporaryDirectory() as work:
        image = Path(work) / 'behavior.zx'
        subprocess.run([COMPILER, 'source', PROGRAM, '-o', image], cwd=ROOT, env=env,
                       check=True, timeout=120)
        if any(digest(path) != sha for path, sha in inputs.items()):
            raise RuntimeError('Build inputs changed during compilation')
        artifacts = {image: digest(image), RUNNER: inputs[RUNNER], PROGRAM: inputs[PROGRAM],
                     DISPLAY: inputs[DISPLAY], INVENTORY: inputs[INVENTORY]}
        commands = [('cpython', [sys.executable, PROGRAM]), ('zx', [RUNNER, image])]
        times = {name: [] for name, _ in commands}
        expected = None
        for round_number in range(5):
            for name, command in (commands if round_number % 2 == 0 else reversed(commands)):
                values, elapsed = observe(command, env, features)
                if expected is None:
                    expected = values
                if values != expected:
                    changed = [key for key in sorted(values.keys() | expected.keys())
                               if values.get(key) != expected.get(key)]
                    raise ValueError(f'{name} round {round_number} mismatch: {changed[:10]}')
                if round_number:
                    times[name].append(elapsed)
        if any(digest(path) != sha for path, sha in artifacts.items()):
            raise RuntimeError('Measurement inputs changed during comparison')
        report = {
            'measured': datetime.datetime.now(datetime.UTC).isoformat(),
            'scope': 'Tkinter behavior on a private Xvfb display per process, including display startup, dialog timers, output and exit. One warmup, four alternating rounds.',
            'python': platform.python_version(),
            'platform': platform.platform(),
            'inputs': inputs,
            'image_sha256': artifacts[image],
            'observations': len(expected),
            'observation_sha256': hashlib.sha256(json.dumps(expected, sort_keys=True).encode()).hexdigest(),
            'samples_ns': times,
            'median_ns': {key: statistics.median(samples) for key, samples in times.items()}
        }
    output.write_text(json.dumps(report, indent=2) + '\n')
    print(report['observations'], report['median_ns'])


if __name__ == '__main__':
    main(Path(sys.argv[1]))
