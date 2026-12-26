"""Serial current-tree controls and macro work counts; LABEL names a new capture."""
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[4]
compiler = root / 'build/ziran-compile'
destination = Path(__file__).with_name(sys.argv[1] + '.json')
assert not destination.exists(), destination
cases = ['hello-world/main.ts', 'lua-total/main.py', 'react/main.tsx', 'react/main.lua']
baseline = json.loads(Path(__file__).with_name('p0-profiles.json').read_text())
module_roots = sorted({str(Path(record['module']).relative_to(root / 'modules')).split('/')[0]
                       for row in baseline['rows'] if row['enabled']
                       for record in row['profile']['records']
                       if record['module'].startswith(str(root / 'modules') + '/')})


def digest(path):
    with path.open('rb') as source:
        return hashlib.file_digest(source, 'sha256').hexdigest()


def inputs():
    paths = {str(p.relative_to(root)): digest(p)
            for directory in ['src/compiler', 'examples'] + ['modules/' + name for name in module_roots]
            for p in sorted((root / directory).rglob('*'))
            if p.is_file() and not any(part in {'.git', 'build', '__pycache__'}
                                      for part in p.relative_to(root).parts)
            and p.suffix in {'.c', '.h', '.ts', '.tsx', '.js', '.lua', '.py', '.java', '.css', '.toml', '.json', '.list'}}
    for name in ['Makefile', 'ziran', 'ziran.toml', 'ziran.lock', 'modules/catalog.json']:
        if (root / name).is_file():
            paths[name] = digest(root / name)
    return paths


manifest, identity = inputs(), digest(compiler)
rows = []
with tempfile.TemporaryDirectory(prefix='compiler-macros-', dir=os.environ.get('TMPDIR')) as directory:
    scratch = Path(directory)
    env = dict(os.environ, ZIRAN_ROOT=str(root), XDG_CACHE_HOME=str(scratch / 'cache'),
               MAKEFLAGS='-j1', ZIRAN_BUILD_JOBS='1', OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1')
    for case in cases:
        output = scratch / 'program.zx'
        expected = None
        for i in range(8):
            for enabled in ([False, True] if i % 2 else [True, False]):
                started = time.perf_counter()
                child = subprocess.Popen(['timeout', '180', str(compiler), 'build',
                                          str(root / 'examples' / case), '--target', 'zx', '-o', str(output)],
                                         env=dict(env, ZIRAN_COMPILER_PROFILE='1' if enabled else '0'),
                                         stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
                stderr = child.stderr.read().decode()
                _, status, usage = os.wait4(child.pid, 0)
                child.returncode = os.waitstatus_to_exitcode(status)
                elapsed = time.perf_counter() - started
                assert child.returncode == 0, stderr
                image_digest = digest(output)
                expected = expected or image_digest
                assert expected == image_digest
                profile = json.loads(stderr) if enabled else None
                assert not stderr if not enabled else not profile['incomplete']
                if i:
                    rows.append(dict(case=case, enabled=enabled, wall_seconds=elapsed,
                                     user_seconds=usage.ru_utime, system_seconds=usage.ru_stime,
                                     largest_child_rss_kib=usage.ru_maxrss, sha256=image_digest, profile=profile))
        subprocess.run([str(compiler), 'inspect', str(output)], env=env,
                       stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, check=True)
after = inputs()
changed = sorted(name for name in manifest.keys() | after.keys() if manifest.get(name) != after.get(name))
if changed or digest(compiler) != identity:
    destination.with_suffix('.rejected.json').write_text(json.dumps(dict(
        valid=False, changed=changed, compiler_stable=digest(compiler) == identity,
        inputs=manifest, inputs_after=after, rows=rows), indent=2)+'\n')
assert not changed, ('input manifest changed', changed)
assert digest(compiler) == identity, 'compiler changed'
destination.write_text(json.dumps(dict(compiler_sha256=identity, inputs=manifest,
                                      dependency_module_roots=module_roots,
                                      warmup_pairs=1, repetitions=7, rows=rows), indent=2)+'\n')
for case in cases:
    times = sorted(r['wall_seconds'] * 1000 for r in rows if r['case'] == case and not r['enabled'])
    report = next(r['profile'] for r in rows if r['case'] == case and r['enabled'])
    counts = {r['phase']: r['count'] for r in report['records'] if r['phase'].startswith('c99.macro.')}
    print(case, 'median_ms', round(statistics.median(times), 3), 'p95_ms', round(times[-1], 3), counts)
print(destination)
