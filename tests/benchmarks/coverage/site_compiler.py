"""Measure reuse of the SDK compiler objects built for the React DOM report."""
from contextlib import ExitStack
import os
from pathlib import Path
import runpy
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter

ROOT = Path(__file__).resolve().parents[3]
UNITS = ['src/compiler/' + name + '.c' for name in (
    'core/strings', 'core/profile', 'core/diagnostics', 'driver/process',
    'driver/png', 'semantics/types/type_views', 'semantics/checking/check_flow')]


def measure(directory):
    archive = runpy.run_path('tools/compiler-cache.py')['Archive']
    os.environ.update(CCACHE_DIR=str(directory / 'ccache'), CCACHE_NODIRECT='1',
                      CCACHE_COMPILERCHECK='content')
    rule = 'site-args: ; @printf "%s\\n" $(CC) $(COMPILER_FLAGS) $(CLI_CHECK_FLAGS)'
    command = subprocess.check_output(['make', '-sr', '--eval=' + rule, 'site-args'],
                                      text=True).splitlines()

    def build(cached):
        with ExitStack() as stack:
            cc = ['ccache', *command] if cached else command
            group = archive(directory, cc, UNITS, stack, {})
            start = perf_counter()
            results = [group.compile_unit(unit) for unit in UNITS]
            elapsed = perf_counter() - start
            return elapsed, [(obj.read_bytes(), deps) for obj, deps in results]

    cold, expected = build(True)
    samples = [[], []]
    for pair in range(3):
        for warm in (pair % 2, 1 - pair % 2):
            elapsed, result = build(warm)
            assert result == expected, 'Object bytes or compiler dependencies changed'
            samples[warm].append(elapsed)
    stats = dict(line.split() for line in subprocess.check_output(
        ['ccache', '--print-stats'], text=True).splitlines())
    assert int(stats['preprocessed_cache_hit']) == 3 * len(UNITS)
    plain, warm = map(median, samples)
    print(f'{len(UNITS)} units, cold {cold:.3f}s, uncached {plain:.3f}s, warm {warm:.3f}s ({plain / warm:.2f}x)')


if __name__ == '__main__':
    os.chdir(ROOT)
    with TemporaryDirectory(prefix='site-compiler-') as tmp:
        measure(Path(tmp))
