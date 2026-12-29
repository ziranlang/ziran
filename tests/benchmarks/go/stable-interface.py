"""Check stable custom Go sorting and compare launch-to-exit medians in milliseconds."""
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

source = Path(__file__).resolve().with_suffix('.go')
root = source.parents[3]
runner = root / 'build/ziran-run'

with tempfile.TemporaryDirectory() as directory:
    stock = Path(directory) / 'stock'
    image = Path(directory) / 'columns.zx'
    subprocess.run(['go', 'build', '-o', stock, source], cwd=root, check=True)
    subprocess.run(['./ziran', 'build', source, '-o', image], cwd=root, check=True)
    subprocess.run(['make', '-s', '-j1', str(runner)], cwd=root, check=True)
    for size in (512, 2048, 8192):
        data = f'{size}\n'.encode()
        commands = {'go': [stock], 'zx': [runner, image]}
        samples = {'go': [], 'zx': []}
        expected = subprocess.check_output([stock], input=data, timeout=15)
        if not expected.startswith(f'{size} '.encode()):
            raise ValueError(expected)
        for iteration in range(8):
            for name in (('go', 'zx') if iteration % 2 else ('zx', 'go')):
                start = time.perf_counter_ns()
                output = subprocess.check_output(commands[name], input=data, cwd=root, timeout=15)
                elapsed = time.perf_counter_ns() - start
                if output != expected:
                    raise ValueError((name, size, expected, output))
                if iteration:
                    samples[name].append(elapsed / 1e6)
        print(expected.decode().strip(), *(f'{k} {median(v):.3f} ms' for k, v in samples.items()))
