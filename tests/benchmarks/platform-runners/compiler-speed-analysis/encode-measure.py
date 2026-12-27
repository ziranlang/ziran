"""Run against the diagnostic compiler from encode-control.patch. Linux only."""
import gzip
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
BIN = ROOT / 'build/ziran-compile'
APPS = {k: ROOT.parents[1] / 'waozi' / k for k in ('breeze', 'practice')}
ARMS = {'baseline': {'ZIRAN_COUNTER_BASELINE': '1'}, 'scalar': {'ZIRAN_ENCODE_SCALAR': '1'}, 'optimized': {}}
SETTINGS = dict(ZIRAN_ROOT=str(ROOT), ZIRAN_C99_CACHE='0', MAKEFLAGS='-j1', ZIRAN_BUILD_JOBS='1',
                OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1')


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def git(path, *args):
    return subprocess.check_output(['git', '-C', path, *args]).decode().strip()


def manifest(entries):
    files = {BIN, Path(__file__), HERE / 'encode-control.patch', ROOT / 'Makefile', ROOT / 'tools/compiler-cache.py'}
    for directory in [ROOT / 'src/compiler', *(p.parent for p in entries.values() if ROOT.parents[1] in p.parents)]:
        paths = git(directory, 'ls-files', '-z', '--cached', '--others', '--exclude-standard', '--', '.')
        for name in paths.split('\0'):
            path = directory / name
            if path.is_file() and path.suffix in ('.c', '.h', '.inc', '.ts', '.tsx', '.js', '.css', '.toml', '.lock', '.list', '.mk'):
                files.add(path)
    return {os.path.relpath(path, ROOT): digest(path) for path in sorted(files)}


def measure(entry, arm, profiled, scratch):
    env = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_') and k != 'BUILD_DIR'}
    env.update(SETTINGS, **ARMS[arm], XDG_CACHE_HOME=str(scratch / 'cache'),
               ZIRAN_COMPILER_PROFILE=str(int(profiled)), TMPDIR=str(scratch))
    project = entry.parent if entry.parent in APPS.values() else ROOT
    if project != ROOT:
        subprocess.run([BIN, 'install'], cwd=project, env=dict(env, ZIRAN_COMPILER_PROFILE='0'),
                       capture_output=True, check=True, timeout=180)
        deps = Path('ziran/projects') / hashlib.sha256(os.fsencode(ROOT)).hexdigest() / 'dependencies'
        home = Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache')
        for source in (home / deps).glob('*/zx-reference-*.inc'):
            path = scratch / 'cache' / deps / source.parent.name / source.name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.symlink_to(source)
    image = scratch / 'out.zx'
    command = [BIN, 'build', entry, '--target', 'zx', '-o', image]
    with tempfile.TemporaryFile(dir=scratch) as log:
        start = time.perf_counter_ns()
        child = subprocess.Popen(command, cwd=project, env=env, stdout=subprocess.DEVNULL, stderr=log)
        _, status, usage = os.wait4(child.pid, 0)
        wall = time.perf_counter_ns() - start
        child.returncode = os.waitstatus_to_exitcode(status)
        log.seek(0)
        if child.returncode:
            raise RuntimeError(log.read()[-1500:])
        profiles = [json.loads(line) for line in log if line.startswith(b'{"compiler_profile":')]
    assert len(profiles) == int(profiled)
    if profiled:
        report, = profiles
        assert not report['incomplete'] and not report['abandoned_scopes']
        assert sum(r['self_ns'] for r in report['records']) + report['unscoped_ns'] == report['elapsed_ns']
        assert [r['count'] for r in report['records'] if r['phase'] == 'encode.control'] == [list(ARMS).index(arm) + 1]
    subprocess.run([BIN, 'inspect', image], cwd=ROOT, env=dict(env, ZIRAN_COMPILER_PROFILE='0'),
                   stdout=subprocess.DEVNULL, check=True, timeout=120)
    modules = {}
    for report in profiles:
        for record in report['records']:
            if record['module']:
                path = Path(record['module'].removesuffix('#types'))
                record['module'] = record['module'].replace(str(scratch), '$TRIAL')
                if path.is_file():
                    modules[str(path).replace(str(scratch), '$TRIAL')] = digest(path)
                    if ROOT / 'modules' in path.parents:
                        for header in path.parent.glob('*.h'):
                            if header.is_file() and header.suffix == '.h':
                                modules[str(header)] = digest(header)
    return dict(wall_ns=wall, user_s=usage.ru_utime, system_s=usage.ru_stime, rss_kib=usage.ru_maxrss,
                image_sha256=digest(image), image_bytes=image.stat().st_size), profiles, modules


def run(work):
    entries = {k: folder / 'app.tsx' for k, folder in APPS.items()}
    entries.update({k: ROOT / 'examples' / k / 'main.tsx' for k in ('react', 'material-gallery', 'mui')})
    languages = json.loads((HERE / 'languages-final.json').read_text())['cases']
    for ext in ('py', 'lua'):
        source = languages[ext]['versions']['original']
        entries[ext] = work / ext / ('main.' + ext)
        entries[ext].parent.mkdir()
        entries[ext].write_text(source['text'])
        assert digest(entries[ext]) == source['sha256']
    frozen = manifest({})
    meta = dict(host=platform.platform(), settings=SETTINGS, files=frozen, cases={},
                revisions={k: git(p, 'rev-parse', 'HEAD') for k, p in dict(root=ROOT, compiler=ROOT/'src/compiler', **APPS).items()})
    dest = HERE / 'encode-manifest.json'
    with (HERE / 'encode-rows.jsonl').open('x') as rows, (HERE / 'encode-profiles.jsonl.gz').open('xb') as raw, \
            gzip.GzipFile(fileobj=raw, mode='wb', mtime=0) as profiles:
        for case in ('py', 'lua', 'react', 'material-gallery', 'mui', 'practice', 'breeze'):
            entry = entries[case]
            meta['cases'][case] = []
            for attempt in range(3):
                before = manifest({case: entry})
                capture = dict(entry=str(entry), sha256=digest(entry), inputs={k:v for k,v in before.items() if k not in frozen})
                meta['cases'][case].append(capture)
                hashes = set()
                stable = True
                for profiled, trial in [(True, 0), *[(False, i) for i in range(7)], (True, 1), (True, 2)]:
                    for arm in arm_order(trial):
                        assert digest(BIN) == frozen['build/ziran-compile']
                        with tempfile.TemporaryDirectory(dir=work) as tmp:
                            row, reports, modules = measure(entry, arm, profiled, Path(tmp))
                        assert digest(BIN) == frozen['build/ziran-compile']
                        hashes.add(row['image_sha256'])
                        key = dict(case=case, attempt=attempt, trial=trial, arm=arm, profiled=profiled)
                        for report in reports:
                            stable &= capture.setdefault('modules', modules) == modules
                            profiles.write((json.dumps(dict(**key, report=report)).replace(str(work), '$SCRATCH') + '\n').encode())
                            profiles.flush()
                        print(json.dumps(dict(**key, **row)), file=rows, flush=True)
                    if len(hashes) != 1 or not stable:
                        break
                assert manifest({}) == frozen
                after = manifest({case: entry})
                capture['changed_files'] = [k for k in set(before) | set(after) if before.get(k) != after.get(k)]
                capture['stable_modules'] = stable
                capture['verified'] = stable and len(hashes) == 1 and before == after
                dest.write_text(json.dumps(meta, indent=2).replace(str(work), '$SCRATCH') + '\n')
                print(case, attempt, capture['verified'], len(hashes), capture['changed_files'][:3], flush=True)
                if capture['verified']:
                    break
    assert all(attempts[-1]['verified'] for attempts in meta['cases'].values())


def arm_order(trial):
    arms = list(ARMS)
    offset = trial % len(arms)
    arms = arms[offset:] + arms[:offset]
    return arms[::-1] if trial % 2 else arms


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(dir=os.environ['TMPDIR']) as folder:
        run(Path(folder))
