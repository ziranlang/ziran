"""Interleave header-guard-disabled/enabled normal CLI clean, warm and semantic builds."""
import hashlib
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[4]
COMPILER = ROOT / 'build/ziran-compile'
DESTINATION = Path(__file__).with_name(sys.argv[1] + '.json')
assert not DESTINATION.exists(), DESTINATION
CASES = {'react/main.tsx': ('#225b48', '#225b49'),
         'mui/main.tsx': ('#006c4c', '#006c4d'),
         'material-gallery/main.tsx': ('Material UI', 'Material UX'),
         'hello-world/main.lua': ('Hello World', 'Hello Compiler'),
         'hello-world/main.py': ('Hello World', 'Hello Compiler')}


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def inputs(directories):
    result = {}
    for directory in directories:
        for path in sorted((ROOT / directory).rglob('*')):
            if (path.is_file() and '.git' not in path.parts and '__pycache__' not in path.parts
                    and 'build' not in path.relative_to(ROOT).parts):
                result[str(path.relative_to(ROOT))] = digest(path)
    for name in ['Makefile', 'ziran', 'ziran.toml', 'ziran.lock', 'modules/catalog.json']:
        path = ROOT / name
        result[name] = digest(path) if path.is_file() else None
    return result


identity = digest(COMPILER)
rows, profiles, module_roots, changed = [], [], set(), []
result = dict(valid=False, compiler_sha256=identity, rows=rows, profiles=profiles,
              kernel=platform.platform(), command_entry='./ziran build', repetitions=7,
              cache_definition='Alternating ZIRAN_C99_HEADER_GUARDS=0/1, empty task-owned clean namespaces, '
                               'prepopulated per-control warm namespaces, warm kernel pages')
with tempfile.TemporaryDirectory(prefix='compiler-guards-', dir=os.environ.get('TMPDIR')) as directory:
    scratch = Path(directory)
    environment = dict(os.environ, ZIRAN_ROOT=str(ROOT), MAKEFLAGS='-j1',
                       ZIRAN_BUILD_JOBS='1', OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1')

    def build(case, mode, repetition, enabled, profile=False):
        source = ROOT / 'examples' / case
        output = scratch / f'{case.replace("/", "-")}-{mode}-{repetition}-{enabled}.zx'
        cache = scratch / ('empty-' + output.stem if mode == 'clean'
                           else f'warm-{enabled}-' + case.replace('/', '-'))
        command = ['./ziran', 'build', str(source), '--target', 'zx', '-o', str(output)]
        overlay = None
        if mode == 'semantic':
            old, new = CASES[case]
            text = source.read_text()
            assert text.count(old) >= 1, (case, old)
            overlay = json.dumps({str(source): text.replace(old, new, 1)}).encode()
            command += ['--overlay-stdin']
        with tempfile.TemporaryFile() as standard_input:
            if overlay:
                standard_input.write(overlay)
            standard_input.seek(0)
            start = time.perf_counter()
            child = subprocess.Popen(['timeout', '180', *command], cwd=ROOT,
                                     env=dict(environment, XDG_CACHE_HOME=str(cache),
                                              ZIRAN_C99_HEADER_GUARDS=str(enabled),
                                              ZIRAN_COMPILER_PROFILE='1' if profile else '0'),
                                     stdin=standard_input, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
            stderr = child.stderr.read().decode()
            _, status, usage = os.wait4(child.pid, 0)
            child.returncode = os.waitstatus_to_exitcode(status)
            elapsed = time.perf_counter() - start
        assert child.returncode == 0, stderr[:2400]
        assert digest(COMPILER) == identity, 'compiler changed during build'
        row = dict(case=case, mode=mode, repetition=repetition, guards_enabled=enabled, command=command,
                   wall_seconds=elapsed, user_seconds=usage.ru_utime, system_seconds=usage.ru_stime,
                   largest_child_rss_kib=usage.ru_maxrss, sha256=digest(output), bytes=output.stat().st_size)
        if profile:
            reports = [line for line in stderr.splitlines() if line.startswith('{"compiler_profile":')]
            assert len(reports) == 1, stderr[:2400]
            row['profile'] = json.loads(reports[0])
            assert not row['profile']['incomplete']
        else:
            assert all(line.startswith('ziran: local package link ') or not line
                       for line in stderr.splitlines()), stderr[:2400]
        row['cache_bytes'] = sum(p.stat().st_size for p in cache.rglob('*') if p.is_file())
        subprocess.run([str(COMPILER), 'inspect', str(output)], cwd=ROOT, env=environment,
                       stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, check=True)
        return row

    try:
        for case in CASES:
            for enabled in [0, 1]:
                row = build(case, 'warm', -1, enabled, profile=True)
                profiles.append(row)
                module_roots.update(str(Path(r['module']).relative_to(ROOT / 'modules')).split('/')[0]
                                    for r in row['profile']['records']
                                    if r['module'].startswith(str(ROOT / 'modules') + '/'))
        directories = ['src/compiler', 'examples'] + ['modules/' + name for name in sorted(module_roots)]
        before = inputs(directories)
        result.update(inputs=before, recorded_directories=directories)
        for case in CASES:
            expected = {}
            for repetition in range(7):
                order = ['clean', 'warm', 'semantic']
                order = order[repetition % 3:] + order[:repetition % 3]
                for mode in order:
                    for enabled in ([0, 1] if repetition % 2 == 0 else [1, 0]):
                        row = build(case, mode, repetition, enabled)
                        rows.append(row)
                        key = 'semantic' if mode == 'semantic' else 'original'
                        expected.setdefault(key, row['sha256'])
                        assert expected[key] == row['sha256'], (case, mode, 'image mismatch')
            assert expected['semantic'] != expected['original'], case
            for enabled in [0, 1]:
                for mode in ['clean', 'warm']:
                    profiles.append(build(case, mode, -2, enabled, profile=True))
        after = inputs(directories)
        changed = sorted(name for name in before.keys() | after.keys() if before.get(name) != after.get(name))
        assert not changed, ('recorded inputs changed', changed)
        assert digest(COMPILER) == identity
        result['valid'] = True
    finally:
        result.update(changed=changed, compiler_stable=digest(COMPILER) == identity)
        target = DESTINATION if result['valid'] else DESTINATION.with_suffix('.rejected.json')
        target.write_text(json.dumps(result, indent=2) + '\n')

for case in CASES:
    for mode in ['clean', 'warm', 'semantic']:
        for enabled in [0, 1]:
            selected = [r for r in rows if r['case'] == case and r['mode'] == mode
                        and r['guards_enabled'] == enabled]
            print(case, mode, 'guards', enabled, 'median/p95 ms',
                  round(statistics.median(r['wall_seconds'] for r in selected) * 1000, 3),
                  round(max(r['wall_seconds'] for r in selected) * 1000, 3), 'CPU ms',
                  round(statistics.median(r['user_seconds'] + r['system_seconds'] for r in selected) * 1000, 3),
                  'max RSS KiB', max(r['largest_child_rss_kib'] for r in selected),
                  'cache bytes', max(r['cache_bytes'] for r in selected))
print(DESTINATION)
