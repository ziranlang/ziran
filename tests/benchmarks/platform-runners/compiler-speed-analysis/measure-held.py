"""Alternate full traversal and ordered replay using a diagnostic compiler build."""
import argparse
import json
import os
from pathlib import Path
import runpy
import subprocess

HERE = Path(__file__).resolve().parent
cold = runpy.run_path(str(HERE / 'measure-cold.py'))
root, compiler, digest = (cold[k] for k in ('root', 'compiler', 'digest'))
header = root / 'src/compiler/semantics/checking/held_types.h'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('sources', nargs='+', type=Path)
    parser.add_argument('--pairs', type=int, default=4)
    parser.add_argument('--production', type=Path, help='verify production against this diagnostic capture')
    args = parser.parse_args()
    if args.output.exists() or args.pairs < 0:
        parser.error('use a new destination and nonnegative pair count')
    sources = [s.resolve() for s in args.sources]
    files = [compiler, header, HERE / 'measure-cold.py', Path(__file__), *sources]
    for source in sources:
        files.extend(p for p in (source.parent / 'ziran.lock', source.parent / 'ziran.toml') if p.is_file())
    inputs = {str(p): digest(p) for p in files}
    rows, expected, counts = [], {}, {}
    if args.production:
        old = json.loads(args.production.read_text())
        expected = {r['source']: r['sha256'] for r in old['rows']}
        if not old['valid'] or any(inputs[str(s)] != old['inputs'][str(s)] for s in sources):
            raise RuntimeError('invalid baseline or changed source')
    elif b'ZIRAN_HELD_CONTROL' not in compiler.read_bytes():
        raise RuntimeError('requires the diagnostic patch recorded in the capture')
    repo = root / 'src/compiler'
    result = dict(valid=False, inputs=inputs, rows=rows, direct=True, cache='fresh XDG per build, ZIRAN_C99_CACHE=0',
                  compiler_base=subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=repo, text=True).strip(),
                  patch=subprocess.check_output(['git', 'diff', 'HEAD', '--', str(header)], cwd=repo, text=True),
                  control='ZIRAN_HELD_CONTROL=1 for traversal, unset for replay', production=bool(args.production))
    os.environ['ZIRAN_C99_CACHE'] = '0'
    try:
        for pair in range(-1, args.pairs):
            for source in (sources if pair % 2 else reversed(sources)):
                for mode in (['production'] if args.production else (['walk', 'replay'] if pair % 2 else ['replay', 'walk'])):
                    os.environ.pop('ZIRAN_HELD_CONTROL', None)
                    if mode == 'walk':
                        os.environ['ZIRAN_HELD_CONTROL'] = '1'
                    row = cold['compile_once'](source, pair < 0, True)
                    row.update(pair=pair, source=str(source), mode=mode)
                    rows.append(row)
                    if expected.setdefault(str(source), row['sha256']) != row['sha256'] or digest(compiler) != inputs[str(compiler)]:
                        raise RuntimeError('image or compiler changed')
                    metrics = {}
                    if pair < 0:
                        for r in row['profile']['records']:
                            k = r['phase']
                            if k.startswith('held.') or k in ('types', 'types.held'):
                                metrics[k] = r['count'] if k.startswith('held.') else r['inclusive_ns'] / 1e6
                        if not args.production:
                            same = {k: metrics[k] for k in ('held.round', 'held.actions', 'held.calls', 'held.result_count')}
                            if counts.setdefault(source, same) != same:
                                raise RuntimeError('held operations changed')
                    print(source.parent.name, mode, pair, round(row['ms'], 2), round(row['cpu_ms'], 2), metrics, flush=True)
        if any(digest(p) != inputs[str(p)] for p in files):
            raise RuntimeError('inputs changed')
        result['valid'] = True
    finally:
        with args.output.open('x') as stream:
            json.dump(result, stream, separators=(',', ':'))
            stream.write('\n')


if __name__ == '__main__':
    main()
