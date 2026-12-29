"""Alternate verified launches of fixed images with different ZX interpreter objects."""
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RUNTIME = ROOT / 'zx-runtime'
FLAGS = ['cc', '-std=c11', '-O2', '-D_DEFAULT_SOURCE', '-DZX_PORTABLE', '-Isrc',
         '-I.deps/spec/src', '-iquote', 'src/zx']


def source(revision, name):
    return subprocess.check_output(['git', 'show', f'{revision}:src/zx/{name}'], cwd=RUNTIME)


def build(work, revision):
    objects = []
    for unit in ('execute', 'value', 'native'):
        code = source(revision, unit + '.c')
        for header in ('array_methods.h', 'small_heap.h'):
            directive = f'#include "{header}"'.encode()
            if directive in code:
                code = code.replace(directive, source(revision, header))
        obj = work / (unit + '.o')
        subprocess.run([*FLAGS, '-x', 'c', '-', '-c', '-o', obj], cwd=RUNTIME,
                       input=code, check=True)
        objects.append(obj)
    exe = work / revision
    subprocess.run([*FLAGS, '../zx-runner/native/main.c', '../zx-runner/native/console.c',
                    'src/zx/context.c', 'modules/json/host.c', *objects, 'build/libzx.a',
                    '-lm', '-o', exe], cwd=RUNTIME, check=True)
    return exe


def main():
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        # The first pair isolates dispatch. The third includes the vector loops.
        hosts = [build(work, rev) for rev in ('5566539', 'ad55946', '585f801')]
        for case in ('dispatch', 'vector-views'):
            path = HERE / (case + '.ts')
            expected = subprocess.check_output(['node', path])
            image = work / (case + '.zx')
            subprocess.run(['./ziran', 'build', path, '-o', image], cwd=ROOT, check=True)
            samples = {host: [] for host in hosts}
            for trial in range(18):
                for host in hosts[::1 if trial % 2 else -1]:
                    start = time.perf_counter_ns()
                    output = subprocess.check_output([host, image], timeout=30)
                    elapsed = time.perf_counter_ns() - start
                    if output != expected:
                        raise ValueError((case, host.name, expected, output))
                    if trial >= 2:
                        samples[host].append(elapsed / 1e6)
            for host, times in samples.items():
                print(case, host.name, 'median ms', round(statistics.median(times), 3))


if __name__ == '__main__':
    main()
