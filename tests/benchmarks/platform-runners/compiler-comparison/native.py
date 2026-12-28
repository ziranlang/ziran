"""Supplementary Ziran native measurements with one cold SDK and repeated builds."""
from compare import HOST, ROOT, digest, inputs, timed
import json
import os
from pathlib import Path
import sys
import tempfile


def main():
    results = dict(host=digest(HOST), cpu=sorted(os.sched_getaffinity(0)), cases={})
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=folder,
                   ZIRAN_COMPILER_PROFILE='0', ZIRAN_BUILD_JOBS='1')
        for label, source, expected in inputs(work):
            rows = []
            for i in range(6):
                dest = work / f'{label}-{i}'
                build, _ = timed([HOST, 'build', source, '-Ispec/zx-spec/src', '--target', 'native', '-o', dest], env)
                row = dict(build=build, bytes=dest.stat().st_size, sha256=digest(dest))
                if expected:
                    row['run'], actual = timed([dest], env)
                    if actual != expected:
                        raise RuntimeError((label, actual, expected))
                rows.append(row)
                print(label, i, build['ms'], flush=True)
            results['cases'][label] = dict(sha256=digest(source), samples=rows)
    if digest(HOST) != results['host']:
        raise RuntimeError('compiler changed during measurement')
    with Path(sys.argv[1]).open('x') as f:
        json.dump(results, f, indent=2)
        f.write('\n')


if __name__ == '__main__':
    main()
