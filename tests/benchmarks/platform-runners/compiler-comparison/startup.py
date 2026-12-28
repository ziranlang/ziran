"""Separate portable compiler startup from minimal C and stdio builds."""
import json
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

from compare import HOST, READER, ROOT, digest, timed


def main(guest, target):
    prefix = [HOST, 'run', guest, '--']
    samples = {k: [] for k in ('usage', 'minimal', 'stdio')}
    data = dict(host=digest(HOST), guest=digest(guest), cpu=sorted(os.sched_getaffinity(0)),
                load=os.getloadavg(), samples_ms=samples)
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=folder, ZIRAN_COMPILER_PROFILE='0')
        dest = work / 'main.zx'
        for label, header in [('minimal', ''), ('stdio', '#include <stdio.h>\n')]:
            (work / f'{label}.c').write_text(header + 'int main(void) { return 0; }\n')
        for i in range(9):
            keys = list(samples)
            start = i % len(keys)
            for key in keys[start:] + keys[:start]:
                if key == 'usage':
                    begin = time.perf_counter_ns()
                    p = subprocess.run(prefix, env=env, capture_output=True)
                    ms = (time.perf_counter_ns() - begin) / 1e6
                    if not p.returncode or b'usage: compiler.zx' not in p.stderr:
                        raise RuntimeError(p.stderr[:500])
                else:
                    dest.unlink(missing_ok=True)
                    row, _ = timed([*prefix, 'build', work / f'{key}.c', '-o', dest], env)
                    ms = row['ms']
                    timed([READER, dest], env)
                    timed([HOST, 'run', dest], env)
                samples[key].append(ms)
    if data['host'] != digest(HOST) or data['guest'] != digest(guest):
        raise RuntimeError('compiler changed during run')
    print({k: statistics.median(v) for k, v in samples.items()})
    with target.open('x') as out:
        json.dump(data, out, indent=2)
        out.write('\n')


if __name__ == '__main__':
    main(*map(Path, sys.argv[1:]))
