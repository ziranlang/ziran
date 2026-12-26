"""Compare the profiler's original and indexed lookups with profiling off."""
import argparse
import gzip
import hashlib
import json
import os
from pathlib import Path
import platform
import runpy
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
helpers = runpy.run_path(str(HERE / 'encode-measure.py'))
ROOT, BIN, digest = (helpers[k] for k in ('ROOT', 'BIN', 'digest'))
APPS, git, manifest = (helpers[k] for k in ('APPS', 'git', 'manifest'))


def measure(source, mode):
    with tempfile.TemporaryDirectory(prefix='profile-lookup-') as directory:
        work = Path(directory).resolve()
        directory = str(work)
        cache = work / 'cache'
        env = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_') and k != 'BUILD_DIR'}
        env.update(helpers['SETTINGS'], XDG_CACHE_HOME=str(cache), TMPDIR=directory, ZIRAN_COMPILER_PROFILE='0')
        subprocess.run([BIN, 'install'], cwd=source.parent, env=env, check=True, timeout=180,
                       stdout=subprocess.DEVNULL)
        deps = Path('ziran/projects') / hashlib.sha256(os.fsencode(ROOT)).hexdigest() / 'dependencies'
        home = Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache')
        for include in (home / deps).glob('*/zx-reference-*.inc'):
            target = cache / deps / include.parent.name / include.name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.symlink_to(include)
        image = work / 'app.zx'
        settings = dict(env, ZIRAN_COMPILER_PROFILE=str(int(mode != 'off')))
        if mode == 'linear':
            settings['ZIRAN_PROFILE_LINEAR'] = '1'
        with tempfile.TemporaryFile(dir=work) as log:
            start = time.perf_counter_ns()
            with subprocess.Popen([BIN, 'build', source, '--target', 'zx', '-o', image], cwd=source.parent,
                                  env=settings, stdout=subprocess.DEVNULL, stderr=log) as child:
                _, status, usage = os.wait4(child.pid, 0)
                elapsed = time.perf_counter_ns() - start
                child.returncode = os.waitstatus_to_exitcode(status)
            log.seek(0)
            if child.returncode:
                raise RuntimeError(log.read()[-1500:])
            reports = [json.loads(line) for line in log if line.startswith(b'{"compiler_profile":')]
        assert len(reports) == int(mode != 'off')
        row = dict(ms=elapsed / 1e6, cpu_ms=(usage.ru_utime + usage.ru_stime) * 1000, rss_kib=usage.ru_maxrss,
                   size=image.stat().st_size, sha256=digest(image))
        modules = {}
        if reports:
            row['profile'], = reports
            for r in row['profile']['records']:
                path = Path(r['module'].removesuffix('#types'))
                r['module'] = r['module'].replace(directory, '$TRIAL')
                if path.is_file() and str(path).replace(directory, '$TRIAL') not in modules:
                    for item in [path, *path.parent.glob('*.h')]:
                        name = str(item).replace(directory, '$TRIAL')
                        if item.is_file() and name not in modules:
                            modules[name] = digest(item)
        subprocess.run([BIN, 'inspect', image], cwd=ROOT, env=env, stdout=subprocess.DEVNULL, check=True, timeout=60)
        return row, modules


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('case', choices=APPS)
    parser.add_argument('--rounds', type=int, default=3)
    parser.add_argument('--production', action='store_true')
    args = parser.parse_args()
    if args.output.exists() or args.rounds < 1:
        parser.error('require a new output and positive rounds')
    project = APPS[args.case]
    source = project / 'app.tsx'
    repo = ROOT / 'src/compiler'
    files = manifest({args.case: source})
    for script in ('profile-index-measure.py', 'profile-index-control.py', 'encode-measure.py'):
        files[str((HERE / script).relative_to(ROOT))] = digest(HERE / script)
    assert (b'ZIRAN_PROFILE_LINEAR' in BIN.read_bytes()) == (not args.production)
    rows, modules = [], {}
    result = dict(valid=False, rows=rows, files=files, modules=modules, host=platform.platform(),
                  case=args.case, entry=str(source), production=args.production,
                  revisions={k: git(p, 'rev-parse', 'HEAD') for k, p in dict(root=ROOT, compiler=repo, app=project).items()},
                  patch=git(repo, 'diff', 'HEAD', '--', 'core/profile.c') + '\n')
    modes = ['indexed', 'off'] if args.production else ['linear', 'indexed', 'off']
    expected = None
    try:
        for trial in range(args.rounds):
            for mode in modes:
                assert digest(BIN) == files['build/ziran-compile']
                row, current = measure(source, mode)
                row.update(mode=mode, trial=trial)
                rows.append(row)
                assert digest(BIN) == files['build/ziran-compile']
                assert row['sha256'] == rows[0]['sha256'], 'image changed'
                report = row.get('profile')
                if report:
                    records = report['records']
                    assert not report['incomplete'] and not report['abandoned_scopes']
                    assert sum(r['self_ns'] for r in records) + report['unscoped_ns'] == report['elapsed_ns']
                    keys = [(r['phase'], r['module'], r['calls'], r['count']) for r in records]
                    if expected is None:
                        expected = keys
                        modules.update(current)
                    assert modules == current, 'module inputs changed'
                    assert keys == expected, 'record order or counts changed'
                print(args.case, trial, mode, round(row['ms'], 2), round(row['cpu_ms'], 2), flush=True)
            modes = modes[1:] + modes[:1]
        result['valid'] = True
    except Exception as error:
        result['error'] = repr(error)
        raise
    finally:
        result['changed'] = [p for p, sha in {**files, **modules}.items()
                             if not p.startswith('$TRIAL/') and (not (ROOT / p).is_file() or digest(ROOT / p) != sha)]
        if result['changed']:
            result['valid'] = False
        with gzip.open(args.output, 'xt') as stream:
            json.dump(result, stream, separators=(',', ':'))
            stream.write('\n')
    assert result['valid'], result['changed']


if __name__ == '__main__':
    main()
