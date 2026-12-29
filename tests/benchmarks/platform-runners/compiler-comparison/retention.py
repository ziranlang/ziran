"""Measure a complete cache trim using two builds of tests/cache_retention.c."""
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile
import time


def trim(binary):
    with tempfile.TemporaryDirectory() as home:
        objects = Path(home) / 'ziran' / 'objects'
        objects.mkdir(parents=True, mode=0o700)
        old = time.time() - 7200
        for i in range(36):
            path = objects / f'{i:064x}.zo'
            path.write_bytes(b'x' * 8192)
            os.utime(path, (old, old))
            assert path.stat().st_blocks == 16
        env = dict(os.environ, XDG_CACHE_HOME=home, ZIRAN_CACHE_RESERVE_GIB='0')
        start = time.perf_counter_ns()
        subprocess.run([binary, 'maintain'], env=env, check=True, timeout=30)
        elapsed = time.perf_counter_ns() - start
        assert len(list(objects.iterdir())) == 2
        return elapsed / 1e6


def main(before, after, output):
    tools = [('before', before), ('after', after)]
    samples = {name: [] for name, _ in tools}
    for i in range(8):
        for name, binary in (tools[::-1] if i % 2 else tools):
            samples[name].append(trim(binary))
    print({name: median(times) for name, times in samples.items()})
    with open(output, 'x') as stream:
        json.dump(dict(cpu=sorted(os.sched_getaffinity(0)), ms=samples), stream, indent=2)
        stream.write('\n')


if __name__ == '__main__':
    main(*sys.argv[1:])
