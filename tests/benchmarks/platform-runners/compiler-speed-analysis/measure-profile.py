import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

root = Path('/mnt/storage/Projects/ziran')
compiler = root / 'build/ziran-compile'
destination = root / 'tests/benchmarks/platform-runners/compiler-speed-analysis/p1a-profiles.json'
previous = json.loads(destination.with_name('p0-profiles.json').read_text())
expected = {r['case']: r['sha256'] for r in previous['rows']}
identity = hashlib.sha256(compiler.read_bytes()).hexdigest()


def inputs():
    paths = [p for directory in ['src/compiler', 'modules', 'examples']
             for p in (root / directory).rglob('*') if p.is_file()
             and not any(part in {'.git', 'build', '__pycache__'} for part in p.relative_to(root).parts)
             and p.suffix in {'.c', '.h', '.ts', '.tsx', '.js', '.lua', '.py', '.java', '.toml', '.json', '.list'}]
    return {str(p.relative_to(root)): hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(paths)}


manifest = inputs()
rows = []
with tempfile.TemporaryDirectory(prefix='compiler-p1a-', dir=os.environ.get('TMPDIR')) as folder:
    scratch = Path(folder)
    env = dict(os.environ, ZIRAN_ROOT=str(root), XDG_CACHE_HOME=str(scratch / 'cache'),
               MAKEFLAGS='-j1', ZIRAN_BUILD_JOBS='1')
    for case in expected:
        output = scratch / 'program.zx'
        for i in range(8):
            for enabled in ([False, True] if i % 2 else [True, False]):
                started = time.perf_counter()
                child = subprocess.Popen([str(compiler), 'build', str(root / 'examples' / case),
                                          '--target', 'zx', '-o', str(output)],
                                         env=dict(env, ZIRAN_COMPILER_PROFILE='1' if enabled else '0'),
                                         stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
                stderr = child.stderr.read().decode()
                _, status, usage = os.wait4(child.pid, 0)
                child.returncode = os.waitstatus_to_exitcode(status)
                elapsed = time.perf_counter() - started
                assert child.returncode == 0, stderr
                digest = hashlib.sha256(output.read_bytes()).hexdigest()
                assert digest == expected[case], (case, digest, expected[case])
                profile = json.loads(stderr) if enabled else None
                if not enabled:
                    assert not stderr
                else:
                    assert not profile['incomplete']
                if i:
                    rows.append(dict(case=case, enabled=enabled, wall_seconds=elapsed,
                                     user_seconds=usage.ru_utime, system_seconds=usage.ru_stime,
                                     largest_child_rss_kib=usage.ru_maxrss, sha256=digest, profile=profile))
assert hashlib.sha256(compiler.read_bytes()).hexdigest() == identity
assert inputs() == manifest, 'source inputs changed during capture'
destination.write_text(json.dumps(dict(compiler_sha256=identity, inputs=manifest,
                                      warmup_pairs=1, repetitions=7, rows=rows), indent=2)+'\n')
for case in expected:
    plain = [r['wall_seconds'] for r in rows if r['case'] == case and not r['enabled']]
    measured = [r['wall_seconds'] for r in rows if r['case'] == case and r['enabled']]
    print(case, 'plain_ms', round(statistics.median(plain)*1000, 3),
          'profile_ms', round(statistics.median(measured)*1000, 3))
    record = next(r['profile'] for r in rows if r['case'] == case and r['enabled'])
    phases = {}
    for r in record['records']:
        phases[r['phase']] = phases.get(r['phase'], 0) + r['self_ns']
    print('phase_self_ms', {key: round(value/1e6, 3) for key,value in phases.items() if value > 1e5},
          'unscoped_ms', round(record['unscoped_ns']/1e6, 3))
    print('header_counts', {r['phase']: r['count'] for r in record['records']
                            if r['phase'].startswith('c99.header.')})
print(destination)
