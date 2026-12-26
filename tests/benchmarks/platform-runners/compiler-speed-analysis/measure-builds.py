"""Score the normal CLI with isolated empty/warm caches and semantic overlays."""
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

root = Path(__file__).resolve().parents[4]
compiler = root / 'build/ziran-compile'
destination = Path(__file__).with_name(sys.argv[1] + '.json')
assert not destination.exists(), destination
cases = {'react/main.tsx': ('#225b48', '#225b49'),
         'mui/main.tsx': ('#006c4c', '#006c4d'),
         'material-gallery/main.tsx': ('Material UI', 'Material UX')}


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def inputs(directories):
    result = {}
    for directory in directories:
        for path in sorted((root / directory).rglob('*')):
            if (path.is_file() and '.git' not in path.parts and '__pycache__' not in path.parts
                    and 'build' not in path.relative_to(root).parts):
                result[str(path.relative_to(root))] = digest(path)
    for name in ['Makefile', 'ziran', 'ziran.toml', 'ziran.lock', 'modules/catalog.json']:
        path = root / name
        result[name] = digest(path) if path.is_file() else None
    return result


identity = digest(compiler)
rows, profiles, module_roots, changed = [], [], set(), []
result = dict(valid=False, compiler_sha256=identity, rows=rows, profiles=profiles,
              kernel=platform.platform(), command_entry='./ziran build', repetitions=7,
              cache_definition='Empty task-owned derived-cache directory, warm kernel pages; host compiler already built')
with tempfile.TemporaryDirectory(prefix='compiler-builds-', dir=os.environ.get('TMPDIR')) as directory:
    scratch = Path(directory)
    environment = dict(os.environ, ZIRAN_ROOT=str(root), MAKEFLAGS='-j1',
                       ZIRAN_BUILD_JOBS='1', OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1')

    def build(case, mode, repetition, profile=False):
        source = root / 'examples' / case
        output = scratch / f'{case.replace("/", "-")}-{mode}-{repetition}.zx'
        cache = scratch / ('empty-' + output.stem if mode == 'clean' else 'warm-' + case.replace('/', '-'))
        command = ['./ziran', 'build', str(source), '--target', 'zx', '-o', str(output)]
        overlay = None
        if mode == 'semantic':
            old, new = cases[case]
            text = source.read_text()
            assert text.count(old) >= 1, (case, old)
            overlay = json.dumps({str(source): text.replace(old, new, 1)}).encode()
            command += ['--overlay-stdin']
        # An already populated regular stdin avoids pipe backpressure between
        # a large overlay and compiler stderr. Preparing it is outside timing.
        with tempfile.TemporaryFile() as standard_input:
            if overlay:
                standard_input.write(overlay)
            standard_input.seek(0)
            start = time.perf_counter()
            child = subprocess.Popen(['timeout', '180', *command], cwd=root,
                                     env=dict(environment, XDG_CACHE_HOME=str(cache),
                                              ZIRAN_COMPILER_PROFILE='1' if profile else '0'),
                                     stdin=standard_input, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
            stderr = child.stderr.read().decode()
            _, status, usage = os.wait4(child.pid, 0)
            child.returncode = os.waitstatus_to_exitcode(status)
            elapsed = time.perf_counter() - start
        assert child.returncode == 0, stderr[:2400]
        assert digest(compiler) == identity, 'compiler changed during build'
        row = dict(case=case, mode=mode, repetition=repetition, command=command,
                   wall_seconds=elapsed, user_seconds=usage.ru_utime, system_seconds=usage.ru_stime,
                   largest_child_rss_kib=usage.ru_maxrss, sha256=digest(output), bytes=output.stat().st_size)
        if profile:
            reports = [line for line in stderr.splitlines() if line.startswith('{"compiler_profile":')]
            assert len(reports) == 1, ('expected one profile', stderr[:2400])
            row['profile'] = json.loads(reports[0])
            row['driver_stderr'] = stderr
            assert not row['profile']['incomplete']
        else:
            row['driver_stderr'] = stderr
            assert all(line.startswith('ziran: local package link ') or not line
                       for line in stderr.splitlines()), stderr[:2400]
        subprocess.run([str(compiler), 'inspect', str(output)], cwd=root, env=environment,
                       stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, check=True)
        return row

    try:
        # Discover the measured module directories, and prepopulate the warm namespaces.
        for case in cases:
            row = build(case, 'warm', -1, profile=True)
            profiles.append(row)
            module_roots.update(str(Path(record['module']).relative_to(root / 'modules')).split('/')[0]
                                for record in row['profile']['records']
                                if record['module'].startswith(str(root / 'modules') + '/'))
        directories = ['src/compiler', 'examples'] + ['modules/' + name for name in sorted(module_roots)]
        before = inputs(directories)
        result.update(inputs=before, recorded_directories=directories)
        for case in cases:
            expected = {}
            for repetition in range(7):
                order = ['clean', 'warm', 'semantic']
                order = order[repetition % 3:] + order[:repetition % 3]
                for mode in order:
                    row = build(case, mode, repetition)
                    rows.append(row)
                    key = 'semantic' if mode == 'semantic' else 'original'
                    expected.setdefault(key, row['sha256'])
                    assert expected[key] == row['sha256'], (case, mode, 'nondeterministic image')
            assert expected['semantic'] != expected['original'], case
            profiles.append(build(case, 'clean', -2, profile=True))
            profiles.append(build(case, 'warm', -2, profile=True))
        after = inputs(directories)
        changed = sorted(name for name in before.keys() | after.keys() if before.get(name) != after.get(name))
        assert not changed, ('recorded inputs changed', changed)
        assert digest(compiler) == identity
        result['valid'] = True
    finally:
        result.update(changed=changed, compiler_stable=digest(compiler) == identity)
        target = destination if result['valid'] else destination.with_suffix('.rejected.json')
        target.write_text(json.dumps(result, indent=2) + '\n')

for case in cases:
    for mode in ['clean', 'warm', 'semantic']:
        selected = [r for r in rows if r['case'] == case and r['mode'] == mode]
        print(case, mode, 'wall median/p95 ms',
              round(statistics.median(r['wall_seconds'] for r in selected) * 1000, 3),
              round(max(r['wall_seconds'] for r in selected) * 1000, 3), 'CPU ms',
              round(statistics.median(r['user_seconds'] + r['system_seconds'] for r in selected) * 1000, 3))
print(destination)
