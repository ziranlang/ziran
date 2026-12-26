"""Fresh source-to-ZX control pairs for block input classification; Linux only."""
import argparse
import gzip
import json
import os
from pathlib import Path
import platform
import runpy
import signal
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
cold = runpy.run_path(str(HERE / 'measure-cold.py'))
helpers = runpy.run_path(str(HERE / 'encode-measure.py'))
ROOT, BIN, digest = (cold[k] for k in ('root', 'compiler', 'digest'))
APPS, git, manifest = (helpers[k] for k in ('APPS', 'git', 'manifest'))


def measure(entry, mode, profiled, work):
    env = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_') and k != 'BUILD_DIR'}
    env.update(ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(BIN.parent), XDG_CACHE_HOME=str(work / 'cache'),
               ZIRAN_C99_CACHE='0', ZIRAN_COMPILER_PROFILE=str(int(profiled)), MAKEFLAGS='-j1',
               ZIRAN_BUILD_JOBS='1', OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1', TMPDIR=str(work))
    if mode == 'scalar':
        env['ZIRAN_INPUT_CONTROL'] = '1'
    project = entry.parent if entry.parent in APPS.values() else ROOT
    if project != ROOT:
        subprocess.run([BIN, 'install'], cwd=project, env=dict(env, ZIRAN_COMPILER_PROFILE='0'),
                       capture_output=True, check=True, timeout=180)
        import hashlib
        deps = Path('ziran/projects') / hashlib.sha256(os.fsencode(ROOT)).hexdigest() / 'dependencies'
        home = Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache')
        for source in (home / deps).glob('*/zx-reference-*.inc'):
            target = work / 'cache' / deps / source.parent.name / source.name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.symlink_to(source)
    image = work / 'out.zx'
    with tempfile.TemporaryFile(dir=work) as log:
        start = time.perf_counter_ns()
        child = subprocess.Popen([BIN, 'build', entry, '--target', 'zx', '-o', image], cwd=project,
                                 env=env, stdout=subprocess.DEVNULL, stderr=log)
        def expired(signum, frame):
            child.kill()
            raise TimeoutError('compile exceeded 180 seconds')
        previous_alarm = signal.signal(signal.SIGALRM, expired)
        signal.alarm(180)
        try:
            _, status, usage = os.wait4(child.pid, 0)
            child.returncode = os.waitstatus_to_exitcode(status)
        finally:
            signal.alarm(0)
            signal.signal(signal.SIGALRM, previous_alarm)
            if child.poll() is None:
                child.kill()
                child.wait()
        wall = time.perf_counter_ns() - start
        child.returncode = os.waitstatus_to_exitcode(status)
        log.seek(0)
        if child.returncode:
            raise RuntimeError(log.read()[-1500:])
        reports = [json.loads(line) for line in log if line.startswith(b'{"compiler_profile":')]
    assert len(reports) == int(profiled)
    row = dict(ms=wall / 1e6, cpu_ms=1000 * (usage.ru_utime + usage.ru_stime), rss_kib=usage.ru_maxrss,
               sha256=digest(image), size=image.stat().st_size)
    modules = {}
    if profiled:
        report, = reports
        assert not report['incomplete'] and not report['abandoned_scopes']
        assert sum(r['self_ns'] for r in report['records']) + report['unscoped_ns'] == report['elapsed_ns']
        row['profile'] = report
        for record in report['records']:
            source = Path(record['module'].removesuffix('#types'))
            if source.is_file():
                for path in [source, *source.parent.glob('*.h')]:
                    if path.is_file():
                        modules[str(path).replace(str(work), '$TRIAL')] = digest(path)
            record['module'] = record['module'].replace(str(work), '$TRIAL')
    subprocess.run([BIN, 'inspect', image], cwd=ROOT, env=dict(env, ZIRAN_COMPILER_PROFILE='0'),
                   stdout=subprocess.DEVNULL, check=True, timeout=60)
    return row, modules


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--production', type=Path)
    parser.add_argument('--runs', type=int, default=6)
    parser.add_argument('--case', choices=[*APPS, 'react', 'python', 'lua'])
    args = parser.parse_args()
    if args.output.exists() or args.runs < 1:
        parser.error('require a new output and positive run count')
    result = dict(valid=False, host=platform.platform(), rows=[], method='fresh direct processes, private XDG, installed sources outside timer, OS caches retained')
    with tempfile.TemporaryDirectory(prefix='input-pairs-', dir=os.environ.get('TMPDIR')) as directory:
        work = Path(directory)
        entries = {k: p / 'app.tsx' for k, p in APPS.items()}
        entries['react'] = ROOT / 'examples/react/main.tsx'
        languages = json.loads((HERE / 'languages-final.json').read_text())['cases']
        for case, ext in [('python', 'py'), ('lua', 'lua')]:
            source = languages[ext]['versions']['original']
            entries[case] = work / ('main.' + ext)
            entries[case].write_text(source['text'])
            assert digest(entries[case]) == source['sha256']
        if args.case:
            entries = {args.case: entries[args.case]}
        frozen = manifest(entries)
        frozen[str((HERE / 'live-input-measure.py').relative_to(ROOT))] = digest(HERE / 'live-input-measure.py')
        expected, module_hashes = {}, {}
        result['modules'] = module_hashes
        if args.production:
            with gzip.open(args.production, 'rt') as stream:
                previous = json.load(stream)
            assert previous['valid']
            expected = {r['case']: r['sha256'] for r in previous['rows']}
        assert (b'ZIRAN_INPUT_CONTROL' in BIN.read_bytes()) == (not args.production)
        result.update(files=frozen, revisions={k: git(p, 'rev-parse', 'HEAD') for k, p in dict(root=ROOT, compiler=ROOT / 'src/compiler', **APPS).items()},
                      compiler_diff=git(ROOT / 'src/compiler', 'diff', 'HEAD'), production=bool(args.production),
                      inputs={k: dict(path=str(p).replace(str(work), '$SCRATCH'), sha256=digest(p)) for k, p in entries.items()})
        try:
            for pair in ([-1] if args.production else [-1, *range(args.runs), args.runs]):
                for case in (entries if pair % 2 else reversed(entries)):
                    modes = ['production'] if args.production else (['scalar', 'parallel'] if pair % 2 else ['parallel', 'scalar'])
                    for mode in modes:
                        assert digest(BIN) == frozen['build/ziran-compile'], 'compiler replaced'
                        with tempfile.TemporaryDirectory(dir=work) as trial:
                            row, modules = measure(entries[case], mode, pair < 0 or pair == args.runs, Path(trial))
                        row.update(case=case, mode=mode, pair=pair)
                        result['rows'].append(row)
                        assert digest(BIN) == frozen['build/ziran-compile'], 'compiler replaced'
                        assert expected.setdefault(case, row['sha256']) == row['sha256'], 'image changed'
                        if modules:
                            assert module_hashes.setdefault(case, modules) == modules, 'module inputs changed'
                        phases = {}
                        if 'profile' in row:
                            phases = {r['phase']: r['inclusive_ns'] / 1e6 for r in row['profile']['records']
                                      if r['phase'] in ('encode', 'encode.inputs', 'encode.live')}
                        print(case, mode, pair, round(row['ms'], 2), round(row['cpu_ms'], 2), row['rss_kib'], phases, flush=True)
            result['changed'] = [p for p, sha in frozen.items() if '$SCRATCH' not in p and
                                 (not (ROOT / p).is_file() or digest(ROOT / p) != sha)]
            assert not result['changed'], result['changed']
            result['modules'] = module_hashes
            result['valid'] = True
        except Exception as error:
            result['error'] = repr(error)
            raise
        finally:
            result['changed'] = [p for p, sha in frozen.items() if not (ROOT / p).is_file() or digest(ROOT / p) != sha]
            # Preserve both successful and rejected observations even on failure.
            with gzip.open(args.output, 'xt') as stream:
                json.dump(result, stream, separators=(',', ':'))
                stream.write('\n')


if __name__ == '__main__':
    main()
