"""Compile constant-heavy loops and compare verified ZX images on one runner."""
import argparse
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RUNNER = ROOT / 'build/ziran-run'
COMPILER = ROOT / 'build/ziran-compile'


def check(extension, expected, directory, before):
    source = HERE / ('identities.c' if extension == 'c' else 'constants.' + extension)
    image = directory / (source.name + '.zx')
    subprocess.run([COMPILER, 'source', source, '-o', image], check=True)
    images = [before / image.name, image] if before else [image]
    samples = {path: [] for path in images}
    for i in range(22):
        for path in images[::(-1 if i % 2 else 1)]:
            start = time.perf_counter_ns()
            output = subprocess.check_output([RUNNER, path])
            elapsed = time.perf_counter_ns() - start
            if output != f'{expected}\n'.encode():
                raise ValueError(f'{path}: incorrect checksum {output!r}')
            if i >= 2:
                samples[path].append(elapsed)
    for path, timings in samples.items():
        print(path, path.stat().st_size, 'bytes', median(timings) / 1e6, 'ms')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--before', type=Path, help='previously measured image directory')
    parser.add_argument('--save', type=Path, help='new directory for these images')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temporary:
        directory = args.save or Path(temporary)
        if args.save:
            directory.mkdir()
        n = 250000
        check('js', sum(i % 4096 for i in range(n)) * 1440 + n * 65408, directory, args.before)
        check('lua', n * (n - 1) // 2 * 1440 + n * 1048575, directory, args.before)
        total = (n * (n - 1) // 2 + n * 0x80000000) % 2**32
        check('c', f'{total} {n}', directory, args.before)


if __name__ == '__main__':
    main()
