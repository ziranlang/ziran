"""Measure fresh source-to-ZX processes. Compare only byte-identical app images."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import resource
from statistics import median
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[4]
compiler = root / 'build/ziran-compile'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def compile_once(source, profile, direct):
    with tempfile.TemporaryDirectory(prefix='cold-zx-') as directory:
        output = Path(directory) / 'app.zx'
        project = root if root / 'examples' in source.parents else source.parent
        env = dict(os.environ, ZIRAN_ROOT=str(root), BUILD_DIR=str(compiler.parent),
                   XDG_CACHE_HOME=directory, ZIRAN_COMPILER_PROFILE=str(int(profile)),
                   MAKEFLAGS='-j1', ZIRAN_BUILD_JOBS='1', OMP_NUM_THREADS='1')
        # Install locked source dependencies outside the timed compile. Each
        # iteration gets its own package tree and no previous compiler output.
        if project != root and (project / 'ziran.lock').exists():
            subprocess.run([compiler, 'install'], cwd=project, env=dict(env, ZIRAN_COMPILER_PROFILE='0'),
                           stdout=subprocess.DEVNULL, check=True, timeout=180)
            # Some modules include prepared external C source. Make just those
            # inputs visible in the empty cache, never objects or build results.
            key = hashlib.sha256(os.fsencode(root)).hexdigest()
            deps = Path('ziran/projects') / key / 'dependencies'
            home = Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache')
            for include in (home / deps).glob('*/zx-reference-*.inc'):
                target = Path(directory) / deps / include.parent.name / include.name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.symlink_to(include)
        entry = compiler if direct else root / 'ziran'
        command = [entry, 'build', source, '--target', 'zx', '-o', output]
        cpu = resource.getrusage(resource.RUSAGE_CHILDREN)
        start = time.perf_counter_ns()
        run = subprocess.run(command, cwd=project, env=env, capture_output=True, timeout=180)
        elapsed = (time.perf_counter_ns() - start) / 1e6
        end = resource.getrusage(resource.RUSAGE_CHILDREN)
        if run.returncode:
            raise RuntimeError(run.stderr.decode()[-1500:])
        subprocess.run([compiler, 'inspect', output], cwd=root,
                       env=dict(env, ZIRAN_COMPILER_PROFILE='0'),
                       stdout=subprocess.DEVNULL, check=True, timeout=60)
        row = dict(ms=elapsed, cpu_ms=1000 * (end.ru_utime - cpu.ru_utime + end.ru_stime - cpu.ru_stime),
                   sha256=digest(output), size=output.stat().st_size)
        if profile:
            report, = [json.loads(line) for line in run.stderr.splitlines() if line.startswith(b'{"compiler_profile":')]
            if report['incomplete']:
                raise RuntimeError('incomplete compiler profile')
            row['profile'] = report
        return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('sources', nargs='+', type=Path)
    parser.add_argument('--baseline', type=Path)
    parser.add_argument('--direct', action='store_true', help='run the prebuilt compiler without the checkout launcher')
    parser.add_argument('--runs', type=int, default=7)
    args = parser.parse_args()
    cases = {str(path.resolve()): [] for path in args.sources}
    if args.runs < 1 or args.output.exists():
        parser.error('use positive runs and a new destination')
    previous = json.loads(args.baseline.read_text()) if args.baseline else None
    if previous and previous.get('direct', False) != args.direct:
        parser.error('compare the same compiler entry point')
    baseline = previous['cases'] if previous else None
    if baseline is not None and cases.keys() != baseline.keys():
        parser.error('baseline cases differ')
    inputs = {name: digest(Path(name)) for name in cases}
    if previous and previous.get('inputs', inputs) != inputs:
        parser.error('baseline entry source changed')
    binary = digest(compiler)
    names = list(cases)
    for repetition in range(args.runs + 1):
        for name in names:
            row = compile_once(Path(name), repetition == args.runs, args.direct)
            rows = cases[name]
            reference = baseline[name][0] if baseline else (rows or [row])[0]
            if digest(compiler) != binary:
                raise RuntimeError('compiler changed during measurement')
            if digest(Path(name)) != inputs[name] or row['sha256'] != reference['sha256']:
                raise RuntimeError(f'source or generated image changed for {name}')
            rows.append(row)
        names.append(names.pop(0))
    for name, rows in cases.items():
        print(name, 'median wall / CPU ms', *(round(median(r[k] for r in rows[:-1]), 2) for k in ('ms', 'cpu_ms')))
    with args.output.open('x') as stream:
        json.dump(dict(compiler_sha256=binary, direct=args.direct, inputs=inputs, cases=cases), stream, indent=2)
        stream.write('\n')


if __name__ == '__main__':
    main()
