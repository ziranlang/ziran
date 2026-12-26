"""Fresh direct TSX builds, one diagnostic executable, alternating traversal and replay."""
import argparse
import gzip
import json
import os
from pathlib import Path
import platform
import runpy

here = Path(__file__).resolve().parent
cold = runpy.run_path(str(here / 'measure-cold.py'))
helpers = runpy.run_path(str(here / 'encode-measure.py'))
root, compiler, digest = (cold[k] for k in ('root', 'compiler', 'digest'))
apps, git, manifest = (helpers[k] for k in ('APPS', 'git', 'manifest'))
repo = root / 'src/compiler'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--production', type=Path)
    parser.add_argument('--case', choices=[*apps, 'react'])
    parser.add_argument('--profiles-only', action='store_true')
    parser.add_argument('--standalone', action='store_true', help='capture production separately when sources change')
    args = parser.parse_args()
    production = bool(args.production or args.standalone)
    if args.output.exists():
        parser.error('use a new output')
    entries = {k: v / 'app.tsx' for k, v in apps.items()}
    entries['react'] = root / 'examples/react/main.tsx'
    if args.case:
        entries = {args.case: entries[args.case]}
    files = manifest(entries)
    for filename in ('operand-control.py', 'operand-measure.py', 'measure-cold.py'):
        files[str((here / filename).relative_to(root))] = digest(here / filename)
    rows, images, counters, modules = [], {}, {}, {}
    if args.production:
        with gzip.open(args.production) as stream:
            reference = json.load(stream)
        assert reference['valid']
        images = {r['case']: r['sha256'] for r in reference['rows']}
        assert entries.keys() == images.keys()
    assert (b'ZIRAN_OPERAND_CONTROL' in compiler.read_bytes()) == (not production)
    result = dict(valid=False, host=platform.platform(), files=files, rows=rows, modules=modules,
                  inputs={k: str(v) for k, v in entries.items()}, production=production,
                  revisions={k: git(v, 'rev-parse', 'HEAD') for k, v in dict(root=root, compiler=repo, **apps).items()},
                  compiler_diff=git(repo, 'diff', 'HEAD', '--', 'codegen/operand_kinds.h') + '\n')
    os.environ['ZIRAN_C99_CACHE'] = '0'
    try:
        for pair in ([-1] if production or args.profiles_only else range(-1, 9)):
            for case in (entries if pair % 2 else reversed(entries)):
                for mode in (['production'] if production else (['walk', 'replay'] if pair % 2 else ['replay', 'walk'])):
                    os.environ.pop('ZIRAN_OPERAND_CONTROL', None)
                    if mode == 'walk':
                        os.environ['ZIRAN_OPERAND_CONTROL'] = '1'
                    assert digest(compiler) == files['build/ziran-compile']
                    row = cold['compile_once'](entries[case], pair < 0 or pair == 8, True)
                    row.update(case=case, mode=mode, pair=pair)
                    rows.append(row)
                    assert digest(compiler) == files['build/ziran-compile']
                    assert images.setdefault(case, row['sha256']) == row['sha256']
                    metrics = {}
                    if 'profile' in row:
                        profile = row['profile']
                        assert not profile['abandoned_scopes']
                        assert sum(r['self_ns'] for r in profile['records']) + profile['unscoped_ns'] == profile['elapsed_ns']
                        for r in profile['records']:
                            name = r['phase']
                            if name.startswith('operand.') or name == 'types':
                                metrics[name] = r['count'] or r['inclusive_ns'] / 1e6
                            path = Path(r['module'].removesuffix('#types'))
                            if path.is_file():
                                for source in [path, *path.parent.glob('*.h')]:
                                    if source.is_file() and str(source) not in modules:
                                        modules[str(source)] = digest(source)
                        if not production:
                            counts = [metrics['operand.' + key] for key in (mode, 'round', 'mask')]
                            assert counters.setdefault(case, counts) == counts
                    print(case, mode, pair, round(row['ms'], 2), round(row['cpu_ms'], 2), metrics, flush=True)
        result['changed'] = [p for p, sha in {**files, **modules}.items() if not (root / p).is_file() or digest(root / p) != sha]
        assert all(p.startswith('src/compiler/') for p in result['changed']), result['changed']
        result['valid'] = True
    finally:
        with gzip.open(args.output, 'xt') as stream:
            json.dump(result, stream, separators=(',', ':'))
            stream.write('\n')


if __name__ == '__main__':
    main()
