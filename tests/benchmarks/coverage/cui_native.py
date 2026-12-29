"""Compare repeat CUI builds, checking every reported case on each run."""
import os
from pathlib import Path
import shutil
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter

ROOT = Path(__file__).resolve().parents[3]


def measure(directory):
    env = dict(os.environ, CCACHE_DIR=directory)
    env.pop('CCACHE_DISABLE', None)

    def run(cached):
        start = perf_counter()
        output = subprocess.check_output(['python3', '-B', 'tests/coverage/cui/native.py'],
                                         cwd=ROOT, env=env if cached else dict(env, CCACHE_DISABLE='1'))
        return perf_counter() - start, output

    cold, expected = run(True)
    cases = [(group, name) for line in expected.splitlines() for group, *names in [line.split()]
             for name in names]
    assert len(cases) == len(set(cases)) and len(cases) >= 756
    samples = [[], []]
    for pair in range(3):
        for warm in (pair % 2, 1 - pair % 2):
            elapsed, output = run(warm)
            assert output == expected, 'Native CUI case results changed'
            samples[warm].append(elapsed)
    plain, warm = map(median, samples)
    print(f'{len(cases)} cases, cold {cold:.3f}s, uncached {plain:.3f}s, warm {warm:.3f}s ({plain / warm:.2f}x)')
    subprocess.run(['ccache', '--show-stats'], env=env, check=True)


if __name__ == '__main__':
    if not shutil.which('ccache'):
        raise SystemExit('This comparison requires ccache')
    with TemporaryDirectory(prefix='cui-cache-') as directory:
        measure(directory)
