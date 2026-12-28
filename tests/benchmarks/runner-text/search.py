"""Compare validated forward, reverse and missing lookups in alternating order."""
import statistics
import subprocess
import sys
import time

runners = sys.argv[1:] or ['build/ziran-run']
expected = str((len('error: start\n') + 4096 * len('info: café ready\n')) * 256) + '\n'
samples = {runner: [] for runner in runners}
for trial in range(12):
    for runner in reversed(runners) if trial % 2 else runners:
        start = time.perf_counter()
        result = subprocess.check_output([runner, 'build/runner-search.zx'], text=True)
        elapsed = (time.perf_counter() - start) * 1000
        if result != expected:
            raise ValueError((runner, result, expected))
        samples[runner].append(elapsed)
for runner, times in samples.items():
    print(runner, 'launch to exit (ms)', [round(t, 2) for t in times],
          'median', round(statistics.median(times), 2))
