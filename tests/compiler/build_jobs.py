#!/usr/bin/env python3
"""Verify worker admission against nested managed CPU and memory budgets."""
import importlib.util
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('compiler_cache', ROOT / 'tools/compiler-cache.py')
cache = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cache)


def main():
    with tempfile.TemporaryDirectory() as directory:
        fixture = Path(directory)
        group = fixture / 'cgroup' / 'parent' / 'child'
        group.mkdir(parents=True)
        (fixture / 'membership').write_text('0::/parent/child\n')
        memory = fixture / 'meminfo'
        memory.write_text('MemAvailable: 134217728 kB\n')
        files = {'/proc/meminfo': memory,
                 '/proc/self/cgroup': fixture / 'membership',
                 '/sys/fs/cgroup': fixture / 'cgroup'}
        with patch.object(cache, 'Path', side_effect=lambda path: files[str(path)]), \
                patch.object(os, 'sched_getaffinity', return_value=set(range(32))), \
                patch.dict(os.environ, {}, clear=True):
            assert cache.worker_limit() == 32
            (group / 'cpu.max').write_text('800000 100000\n')
            assert cache.worker_limit() == 8
            (group.parent / 'cpu.max').write_text('400000 100000\n')
            assert cache.worker_limit() == 4
            (group.parent / 'memory.max').write_text(str(5 * 1024**3))
            (group.parent / 'memory.current').write_text(str(1024**3))
            assert cache.worker_limit() == 2
            (group / 'memory.high').write_text(str(3 * 1024**3))
            (group / 'memory.current').write_text(str(1024**3))
            assert cache.worker_limit() == 1
            # Reclaimable file cache is not used memory, but never adds headroom.
            (group / 'memory.stat').write_text(f'anon 0\ninactive_file {1024**3}\n')
            assert cache.worker_limit() == 1
            (group / 'memory.high').write_text(str(4 * 1024**3))
            assert cache.worker_limit() == 2
            (group / 'memory.stat').write_text(
                f'inactive_file {1024**3}\nfile_dirty {1024**3 // 2}\nfile_writeback {1024**3 // 2}\n')
            assert cache.worker_limit() == 1
            (group / 'memory.stat').write_text(f'inactive_file {9 * 1024**3}\n')
            assert cache.worker_limit() == 2
            (group / 'memory.high').write_text('max')
            os.environ['ZIRAN_BUILD_JOBS'] = '1'
            assert cache.worker_limit() == 1
            os.environ['ZIRAN_BUILD_JOBS'] = '32'
            os.environ['MAKEFLAGS'] = '-j1'
            assert cache.worker_limit() == 1
            del os.environ['MAKEFLAGS']
            memory.write_text('MemAvailable: 1024 kB\n')
            assert cache.worker_limit() == 1
            os.environ['ZIRAN_BUILD_JOBS'] = '0'
            try:
                cache.worker_limit()
                raise AssertionError('invalid job count accepted')
            except ValueError:
                pass
        # A second process can use the remaining slots, then the full budget.
        probe = """
import runpy, sys
from pathlib import Path
from unittest.mock import patch
jobs = runpy.run_path(sys.argv[1])['parallel_jobs']
with patch.dict(jobs.__wrapped__.__globals__, worker_limit=lambda: 4,
                Path=lambda _: Path(sys.argv[2])):
    with jobs(4) as n:
        print(n)
"""
        slots = fixture / 'slots'
        def available():
            return int(subprocess.check_output([sys.executable, '-c', probe,
                                                cache.__file__, slots]))
        with patch.object(cache, 'worker_limit', return_value=4), \
                patch.object(cache, 'Path', return_value=slots):
            with cache.parallel_jobs(2) as first:
                assert first == 2 and available() == 2
                with cache.parallel_jobs(4) as second:
                    assert second == 2 and available() == 1
            assert available() == 4
    print('PASS worker budget: affinity, nested quotas, memory headroom, explicit limits and validation')


if __name__ == '__main__':
    main()
