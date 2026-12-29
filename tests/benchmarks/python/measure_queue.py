"""Time fresh processes, excluding compilation, with an independent CPython oracle."""
import argparse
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
RUNNER = ROOT / 'build/ziran-run'
GENERATORS = ('sync_generator', 'async_generator', 'async_stream')
ADAPTERS = {
    'sync_generator': ROOT / 'src/compiler/frontends/python/intrinsics.h',
    'async_generator': ROOT / 'modules/python/awaiting.c',
    'async_stream': ROOT / 'modules/python/awaiting.c',
    'queue_fifo': ROOT / 'modules/python-collections/queue.c',
    'deque_repeat': ROOT / 'src/compiler/frontends/python/collections_module.h',
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def measure(case='queue_fifo'):
    source = HERE / (case + '.py')
    with tempfile.TemporaryDirectory() as scratch:
        image = Path(scratch) / (case + '.zx')
        inputs = (source, ADAPTERS[case], RUNNER)
        if case in GENERATORS:
            inputs += (ROOT / 'src/compiler/frontends/python/parser.c',
                       ROOT / 'src/compiler/frontends/typescript/parse_generator.h')
        if case in ('async_generator', 'async_stream'):
            inputs += (ROOT / 'src/compiler/frontends/python/intrinsics.h',
                       ROOT / 'src/compiler/frontends/python/module_support.h',
                       ROOT / 'modules/python/py_coroutine.h')
        hashes = {file.name: digest(file) for file in inputs}
        subprocess.run([ROOT / 'ziran', 'source', source, '-o', image], cwd=ROOT,
                       stdout=subprocess.DEVNULL, check=True, timeout=120)
        commands = {'CPython': [sys.executable, '-I', source], 'ZX': [RUNNER, image]}
        modes = ['']
        if case in GENERATORS:
            modes = ['1024', '16384']
        elif case == 'deque_repeat':
            modes = [f'{op} {n}' for n in (16384, 65536) for op in ('deque', 'list')]
        runs = {}
        expected = {}
        for mode in modes:
            data = (mode + '\n').encode() if mode else b''
            oracle = subprocess.check_output(commands['CPython'], input=data, timeout=60)
            if not oracle.strip():
                raise RuntimeError('Empty CPython reference')
            for runtime, command in commands.items():
                name = (runtime + ' ' + mode).rstrip()
                runs[name] = (command, data)
                expected[name] = oracle
        samples = {name: [] for name in runs}
        for turn in range(8):
            for name in list(runs)[::1 if turn % 2 == 0 else -1]:
                command, data = runs[name]
                start = time.perf_counter_ns()
                result = subprocess.run(command, input=data, cwd=scratch, capture_output=True,
                                        timeout=90, check=True)
                duration = time.perf_counter_ns() - start
                if result.stdout != expected[name] or result.stderr:
                    raise RuntimeError((name, result.stdout, result.stderr))
                if turn:
                    samples[name].append(round(duration / 1e6, 3))
        if hashes != {file.name: digest(file) for file in inputs}:
            raise RuntimeError('Benchmark inputs changed during measurement')
        return {'python': sys.version.split()[0], 'sha256': hashes, 'image': digest(image),
                'output': {k: expected[k].decode() for k in runs if k.startswith('ZX')}
                          if len(modes) > 1 else expected['ZX'].decode(),
                'samples_ms': samples,
                'median_ms': {k: statistics.median(v) for k, v in samples.items()}}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('case', choices=ADAPTERS, nargs='?', default='queue_fifo')
    print(json.dumps(measure(parser.parse_args().case), indent=2))
