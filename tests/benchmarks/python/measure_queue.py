"""Time fresh processes, excluding compilation, with an independent CPython oracle."""
import hashlib
import json
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCE = HERE / 'queue_fifo.py'
RUNNER = ROOT / 'build/ziran-run'
ADAPTER = ROOT / 'modules/python-collections/queue.c'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def measure():
    with tempfile.TemporaryDirectory() as scratch:
        image = Path(scratch) / 'queue.zx'
        inputs = (SOURCE, ADAPTER, RUNNER)
        hashes = {file.name: digest(file) for file in inputs}
        subprocess.run([ROOT / 'ziran', 'source', SOURCE, '-o', image], cwd=ROOT,
                       stdout=subprocess.DEVNULL, check=True, timeout=120)
        commands = {'CPython': [sys.executable, '-I', SOURCE], 'ZX': [RUNNER, image]}
        expected = subprocess.check_output(commands['CPython'], timeout=60)
        if not expected.strip():
            raise RuntimeError('Empty CPython reference')
        samples = {name: [] for name in commands}
        for turn in range(8):
            for name in list(commands)[::1 if turn % 2 == 0 else -1]:
                start = time.perf_counter_ns()
                result = subprocess.run(commands[name], cwd=scratch, capture_output=True,
                                        timeout=90, check=True)
                duration = time.perf_counter_ns() - start
                if result.stdout != expected or result.stderr:
                    raise RuntimeError((name, result.stdout, result.stderr))
                if turn:
                    samples[name].append(round(duration / 1e6, 3))
        if hashes != {file.name: digest(file) for file in inputs}:
            raise RuntimeError('Benchmark inputs changed during measurement')
        return {'python': sys.version.split()[0], 'sha256': hashes, 'image': digest(image),
                'output': expected.decode(), 'samples_ms': samples,
                'median_ms': {k: statistics.median(v) for k, v in samples.items()}}


if __name__ == '__main__':
    print(json.dumps(measure(), indent=2))
