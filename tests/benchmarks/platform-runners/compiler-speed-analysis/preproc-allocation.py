"""Compare C99 token buffer sizing in alternating, uncached full CLI builds."""
import hashlib
import json
import os
import platform
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[4]
BINARY = ROOT / 'build/ziran-compile'
CASES = ['react/main.tsx', 'mui/main.tsx', 'material-gallery/main.tsx', 'hello-world/main.py']
ENV = dict(ZIRAN_C99_CACHE='0', ZIRAN_ROOT=str(ROOT), MAKEFLAGS='-j1', ZIRAN_BUILD_JOBS='1',
           OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1')


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def build(case, pair, enabled, profile):
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as tmp:
        output = Path(tmp) / 'app.zx'
        env = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_') and k != 'BUILD_DIR'}
        env.update(ENV)
        env.update(XDG_CACHE_HOME=str(Path(tmp) / 'empty'), ZIRAN_COMPILER_PROFILE=str(int(profile)),
                   ZIRAN_C99_TOKEN_GROWTH=str(enabled))
        command = ['./ziran', 'build', ROOT / 'examples' / case, '--target', 'zx', '-o', output]
        start = time.perf_counter_ns()
        child = subprocess.Popen(['timeout', '180', *command], env=env, cwd=ROOT, stdout=subprocess.DEVNULL,
                                 stderr=subprocess.PIPE)
        err = child.stderr.read()
        _, status, usage = os.wait4(child.pid, 0)
        elapsed = time.perf_counter_ns() - start
        child.returncode = os.waitstatus_to_exitcode(status)
        if child.returncode:
            raise RuntimeError(err[-1500:])
        row = dict(case=case, pair=pair, enabled=enabled, wall_ms=elapsed / 1e6,
                   cpu_ms=(usage.ru_utime + usage.ru_stime) * 1000, rss_kib=usage.ru_maxrss,
                   sha256=digest(output), size=output.stat().st_size)
        if profile:
            result, = [json.loads(line) for line in err.splitlines() if line.startswith(b'{"compiler_profile":')]
            if result['incomplete']:
                raise RuntimeError('incomplete profile')
            records = result['records']
            row['modules'] = sorted({r['module'] for r in records if r['module']})
            row['preprocess_ms'] = sum(r['inclusive_ns'] for r in records if r['phase'] == 'c99.preprocess') / 1e6
            row['counts'] = {r['phase']: r['count'] for r in records if r['phase'].startswith('c99.') and r['count']}
        subprocess.run([BINARY, 'inspect', output], env=dict(env, ZIRAN_COMPILER_PROFILE='0'),
                       stdout=subprocess.DEVNULL, check=True, timeout=60)
        return row


def manifest(directories):
    files = [ROOT / name for name in ('Makefile', 'ziran', 'tools/compiler-cache.py', 'ziran.toml',
                                      'ziran.lock', 'modules/catalog.json') if (ROOT / name).is_file()]
    for directory in sorted(directories):
        files.extend(path for path in sorted(directory.rglob('*')) if path.is_file()
                     and not {'.git', 'build', '__pycache__'}.intersection(path.parts))
    return {str(path.relative_to(ROOT)): digest(path) for path in files}


def main():
    destination = Path(sys.argv[1])
    if destination.exists():
        raise FileExistsError(destination)
    binary = digest(BINARY)
    directories = {ROOT / 'src/compiler', ROOT / 'src/zx'}
    images, profiles, rows = {}, {}, []
    for case in CASES:
        directories.add((ROOT / 'examples' / case).parent)
        discovery = build(case, -1, 1, True)
        images[case] = discovery['sha256']
        profiles[case] = (discovery['modules'], discovery['counts'])
        rows.append(discovery)
        for name in discovery['modules']:
            path = Path(name)
            if path.is_relative_to(ROOT / 'modules'):
                directories.add(ROOT / 'modules' / path.relative_to(ROOT / 'modules').parts[0])
    inputs = manifest(directories)
    revisions = {name: subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT / name,
                                              text=True).strip() for name in ('.', 'src/compiler')}
    for pair in range(16):
        for case in CASES[pair % len(CASES):] + CASES[:pair % len(CASES)]:
            for enabled in ([1, 0] if pair % 2 else [0, 1]):
                row = build(case, pair, enabled, pair >= 12)
                if images[case] != row['sha256'] or digest(BINARY) != binary:
                    raise RuntimeError(f'compiler or image changed for {case}')
                if pair >= 12 and (row['modules'], row['counts']) != profiles[case]:
                    raise RuntimeError(f'modules or C99 counters changed for {case}')
                rows.append(row)
    if manifest(directories) != inputs or binary != digest(BINARY):
        raise RuntimeError('inputs changed')
    for case in CASES:
        for enabled in (0, 1):
            sample = [r for r in rows if r['case'] == case and r['enabled'] == enabled and r['pair'] >= 0]
            print(case, enabled, *(round(median(r[key] for r in sample if ('preprocess_ms' in r) ==
                                                (key == 'preprocess_ms')), 3)
                                   for key in ('wall_ms', 'cpu_ms', 'rss_kib', 'preprocess_ms')))
    with destination.open('x') as stream:
        json.dump(dict(compiler_sha256=binary, host=platform.platform(), revisions=revisions,
                       harness_sha256=digest(Path(__file__)), cwd=str(ROOT),
                       command='./ziran build $ROOT/examples/$case --target zx -o $TMP/app.zx',
                       cache='empty private XDG_CACHE_HOME per process, warm kernel pages',
                       verified='every image inspected and SHA-256 matched discovery',
                       first_pass_unpaired_desktop_run_ids=['36931d008ef5efe3aa341f5f05181e241037',
                                                            '5d6cca107de298fa5105f8523f3587fb026a'],
                       inputs=inputs, settings=ENV, rows=rows,
                       control='ZIRAN_C99_TOKEN_GROWTH=0 vs 1, pair -1 discovery, 0-11 timed, 12-15 profiled'),
                  stream, indent=2)
        stream.write('\n')


if __name__ == '__main__':
    main()
