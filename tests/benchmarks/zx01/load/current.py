"""Measure current production images with the current SDK loader, without source copies."""
import argparse
import json
import os
from pathlib import Path
import statistics
import subprocess as sp
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from execution import condition
sys.path.insert(0, str(HERE.parent / 'uxn'))
from run import footprint, reference, sha

ROOT = HERE.parents[3]


def probe(image, mode, expected):
    result = sp.run([str(ROOT / 'build/zx01-load-probe'), str(image), mode,
                     'load' if expected is None else 'run'], capture_output=True, timeout=180)
    if result.returncode or result.stdout != (expected or b''):
        raise RuntimeError(f'{image.name}/{mode}: exit {result.returncode}, '
                           f'output {result.stdout!r}, stderr {result.stderr[-800:]!r}')
    load, run, rss = map(int, result.stderr.split())
    if load <= 0 or rss <= 0 or run < 0:
        raise ValueError('Invalid resource measurement')
    row = dict(load_ns=load, peak_kib=rss)
    if expected is not None:
        row.update(execution_ns=run, total_ns=load + run)
    return row


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build', action='store_true')
    p.add_argument('--cpu', type=int)
    p.add_argument('--pairs', type=int, default=0)
    p.add_argument('--output', type=Path)
    args = p.parse_args()
    if args.pairs and (args.pairs < 32 or args.cpu is None or args.output is None):
        p.error('Final timing requires --pairs >=32, --cpu and --output')
    if args.output and args.output.exists():
        p.error('Preserve the existing measurement')
    os.chdir(ROOT)
    for key in list(os.environ):
        if key.startswith('ZIRAN_') or key in ('BUILD_DIR', 'MAKEFLAGS'):
            del os.environ[key]
    os.environ.update(ZIRAN_ROOT=str(ROOT), ZIRAN_COMPILER_JOBS='1', LC_ALL='C')
    if args.build:
        target = ('zx01-load-probe:\n\t$(CC) $(CFLAGS) -Isrc $(LDFLAGS) '
                  '-o build/zx01-load-probe tests/benchmarks/zx01/load/probe.c '
                  '$(filter-out src/zx/main.c,$(ZX_LAUNCH)) $(ZX_POSIX_HOST) -lm\n')
        sp.run(['make', '-j1', '-f', 'Makefile', '-f', '-', 'zx01-load-probe'],
               input=target, text=True, check=True)
    if args.cpu is not None:
        if args.cpu not in os.sched_getaffinity(0):
            p.error('CPU outside the managed affinity budget')
        os.sched_setaffinity(0, {args.cpu})
    images = {name: (ROOT / f'../../kryon/website/live/{name}/index-web.zx', None)
              for name in ('explorer', 'kanban', 'terminal', 'workbook')}
    images.update({name: (ROOT / f'build/zx01-uxn-{name}.zx', reference(rounds))
                   for name, rounds in (('startup', 0), ('workload', 60000))})
    report = dict(sdk=sp.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip(),
                  gitlinks=sp.check_output(['git', 'submodule', 'status', 'src/compiler',
                                           'zx-runtime', 'spec/zx-spec'], text=True),
                  cpu=args.cpu, pairs=args.pairs,
                  runtime_file=footprint(ROOT / 'build/zx01-load-probe'),
                  probe_source_sha256=sha(HERE / 'probe.c'), images={}, samples=[])
    for name, (image, expected) in images.items():
        report['images'][name] = footprint(image)
        for mode in ('eager', 'resident'):
            probe(image, mode, expected)
        print(f'{name}: both loading modes validated', flush=True)
    for pair in range(args.pairs):
        for name, (image, expected) in images.items():
            for mode in ('eager', 'resident'):
                for warm in ((False, True) if pair % 2 else (True, False)):
                    condition(image, warm)
                    row = dict(pair=pair, name=name, mode=mode, warm=warm)
                    row.update(probe(image, mode, expected))
                    report['samples'].append(row)
        print(f'{pair + 1}/{args.pairs}', flush=True)
    for name, (image, _) in images.items():
        if sha(image) != report['images'][name]['sha256']:
            raise ValueError(f'{name}: image changed during measurement')
    if args.pairs:
        report['medians'] = {}
        for name in images:
            for mode in ('eager', 'resident'):
                for warm in (False, True):
                    rows = [row for row in report['samples']
                            if (row['name'], row['mode'], row['warm']) == (name, mode, warm)]
                    key = '/'.join((name, mode, 'warm' if warm else 'cold'))
                    report['medians'][key] = {metric: statistics.median(row[metric] for row in rows)
                                             for metric in rows[0]
                                             if metric.endswith(('_ns', '_kib'))}
        with args.output.open('x') as stream:
            json.dump(report, stream, indent=2)
            stream.write('\n')


if __name__ == '__main__':
    main()
