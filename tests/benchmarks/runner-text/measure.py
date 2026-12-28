"""Run from the SDK root after building output.ts as build/runner-text.zx."""
import statistics
import subprocess
import time

command = ['build/ziran-run', 'build/runner-text.zx']
assert subprocess.check_output(command) == (b'0123456789abcdef' * 4096 + b'\n') * 1024
samples = []
for _ in range(11):
    start = time.perf_counter()
    subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
    samples.append(round((time.perf_counter() - start) * 1000, 2))
print('Launch to exit (ms)', samples, 'median', statistics.median(samples))
