"""Freeze a production link per layout, then compare cold source-to-ZX builds."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
A = runpy.run_path(str(HERE / 'allocation-profile.py'))
H, P, ROOT, BIN, digest, command = (A[k] for k in ('H', 'P', 'ROOT', 'BIN', 'digest', 'command'))
WORK = Path(os.environ['TMPDIR']) / 'type-layout'
MODES = ('original', 'candidate')


def fingerprint(files):
    return hashlib.sha256(json.dumps(files, sort_keys=True).encode()).hexdigest()


def freeze(mode, header_path='src/compiler/core/source.h'):
    directory = WORK / mode
    directory.mkdir(parents=True)
    meta = json.loads((H['CACHE'] / H['PROJECT'] / 'compiler/compiler.json').read_text())
    files = {}
    for unit in meta['units'].values():
        for path, expected in unit.items():
            if path not in files:
                files[path] = digest(ROOT / path)
            if files[path] != expected:
                raise ValueError('stale compiler input ' + path)
    header = files.pop(header_path)
    repo = ROOT / 'src/compiler'
    for name in H['git'](repo, 'ls-files', '-z', '--', 'frontends').split('\0'):
        if name.endswith(('.c', '.h', '.inc', '.mk')):
            files[name] = digest(repo / name)
    files = {os.path.normpath(p): v for p, v in files.items()
             if os.path.normpath(p) != header_path}
    (directory / 'inputs.json').write_text(json.dumps(files))
    probe = directory / 'size'
    subprocess.run(['cc', '-Isrc', '-x', 'c', '-', '-o', probe], cwd=ROOT, check=True,
                   input=b'#include "compiler/core/source.h"\n#include <stdio.h>\nint main(void){printf("%zu",sizeof(Type));}\n')
    binary = A['link'](directory, False)['control']
    record = dict(header=header, inputs=fingerprint(files), config=fingerprint(meta['config']),
                  revision=H['git'](repo, 'rev-parse', 'HEAD'), binary=digest(binary),
                  size=int(subprocess.check_output([probe])))
    A['publish'](directory / 'identity.json', record)
    print(record)


def fixtures(output, current=False):
    package = ROOT / 'src/compiler/frontends/typescript'
    tests = package / 'tests'
    runner = BIN.parent / 'ziran-run'
    results = {}
    compiler = digest(BIN) if current else None
    for mode in (('current',) if current else MODES):
        binary = BIN if current else WORK / mode / 'control'
        with tempfile.TemporaryDirectory(dir=WORK) as tmp:
            work = Path(tmp)
            env = P['environment'](work)
            cases = {}
            suite = runpy.run_path(str(tests / 'check.py'))['FIXTURES']
            flags = ('type-layout-flags', HERE / 'type-layout-flags.ts', lambda *_: '> one two\none two\n')
            for name, source, oracle in (*suite, flags):
                image = work / (name + '.zx')
                run = subprocess.run([binary, 'build', package / source, '--target', 'zx', '-o', image],
                                     cwd=ROOT, env=env, text=True, capture_output=True, timeout=20)
                if run.returncode:
                    if run.returncode != 1 or not run.stderr:
                        raise ValueError(name)
                    cases[name] = dict(passed=False, diagnostic=run.stderr.strip())
                    continue
                command([binary, 'inspect', image], ROOT, env, {})
                if subprocess.check_output([runner, image], env=env, text=True, timeout=20) != oracle(package, work):
                    raise ValueError(name)
                cases[name] = dict(passed=True, image=digest(image))
            for group in ('checking', 'reject'):
                for source in sorted((tests / group).glob('*.ts')):
                    run = subprocess.run([binary, 'check', source], cwd=ROOT, env=env, text=True,
                                         capture_output=True, timeout=20)
                    expected = source.read_text().splitlines()[0].removeprefix('// ')
                    if run.returncode not in (0, 1):
                        raise ValueError(source.name)
                    ok = run.returncode == 0 if group == 'checking' else run.returncode == 1 and expected in run.stderr
                    cases[group + '/' + source.name] = dict(passed=ok, exit=run.returncode,
                                                            stderr=fingerprint(run.stderr))
            results[mode] = cases
    if current:
        if digest(BIN) != compiler or not all(case['passed'] for case in cases.values()):
            raise ValueError('compiler drift or fixture failure')
    elif results['original'] != results['candidate']:
        raise ValueError('fixture image mismatch')
    A['publish'](output, dict(cases=results, current_compiler=compiler, runner=digest(runner),
                              checks={k: sorted(p.name for p in (tests / k).glob('*.ts'))
                                      for k in ('checking', 'reject')}))


def measure(case, output, shared, profile=None):
    app = H['APPS'][case]
    paths = [WORK / mode / 'control' for mode in MODES]
    ids = [json.loads((p.parent / 'identity.json').read_text()) for p in paths]
    if any(ids[0][k] != ids[1][k] for k in ('inputs', 'config')):
        raise ValueError('unrelated compiler input changes')
    refs = H['references']()
    sources = H['sources'](app)
    result = dict(app=case, builds=ids, sources=fingerprint(sources), files=len(sources),
                  references=fingerprint(refs), rows=[], valid=False)
    expected = None
    try:
        if shared:
            folder = WORK / output.stem
            folder.mkdir()
            command([paths[0], 'install'], app, P['environment'](folder), {})
            packages, = (folder / 'cache/ziran/projects').glob('*/packages')

            def package_hash():
                return fingerprint({str(p.relative_to(packages)): digest(p)
                                    for p in packages.rglob('*') if p.is_file()})

            result['package_hash'] = package_hash()
        for pair in range(10 if profile else 9):
            for i in (pair % 2, 1 - pair % 2):
                metered = pair == 8
                binary = paths[i].with_name("metered") if metered else paths[i]
                row = dict(pair=pair, mode=MODES[i], metered=metered)
                if pair == 9:
                    binary = paths[i].with_name('profile')
                    result.setdefault('profiles', []).append(row)
                else:
                    result['rows'].append(row)
                with tempfile.TemporaryDirectory(dir=WORK) as tmp:
                    work = Path(tmp)
                    env = P['environment'](work)
                    if shared:
                        dest = work / 'cache' / packages.relative_to(folder / 'cache')
                        dest.parent.mkdir(parents=True)
                        installed = dest
                        packages.rename(installed)
                    else:
                        command([paths[i], 'install'], app, env, {})
                    for relative in refs:
                        dest = work / 'cache' / relative
                        dest.parent.mkdir(parents=True, exist_ok=True)
                        dest.symlink_to(H['CACHE'] / relative)
                    image = work / 'out.zx'
                    if metered:
                        report = work / 'arena.json'
                        env['ZIRAN_ALLOCATION_REPORT'] = str(report)
                    start = time.perf_counter_ns()
                    log = command([binary, 'build', app / 'app.tsx', '--target', 'zx', '-o', image],
                                  app, env, row)
                    row['wall_ns'] = time.perf_counter_ns() - start
                    if metered:
                        meter = A['validate'](json.loads(report.read_text()), binary)
                        row['meter_sha256'] = digest(binary)
                        row['arena'] = {k: meter[k] for k in ('largest_used', 'largest_capacity', 'attributed')}
                    if pair == 9:
                        row['profile_sha256'] = digest(binary)
                        row['rounds'] = profile(log)
                    row['image'] = digest(image)
                    row['bytes'] = image.stat().st_size
                    if shared:
                        installed.rename(packages)
                    command([paths[i], 'inspect', image], ROOT, env, {})
                    expected = expected or row['image']
                    if row['image'] != expected:
                        raise ValueError('image mismatch')
            now = H['sources'](app)
            if now != sources or H['references']() != refs:
                result['changed'] = sorted(k for k in now.keys() | sources.keys() if now.get(k) != sources.get(k))
                raise ValueError('app inputs changed')
            if any(digest(p) != identity['binary'] for p, identity in zip(paths, ids)):
                raise ValueError('compiler changed')
        if shared and result['package_hash'] != package_hash():
            raise ValueError('installed package sources changed')
        result['valid'] = True
    finally:
        A['publish'](output, result)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=(*MODES, "fixtures", "current", *H['APPS']))
    parser.add_argument('output', nargs='?', type=Path)
    parser.add_argument('--shared-packages', action='store_true')
    args = parser.parse_args()
    if args.action in MODES:
        freeze(args.action)
    elif args.output and not args.output.exists():
        if args.action in ("fixtures", "current"):
            fixtures(args.output, args.action == "current")
        else:
            measure(args.action, args.output, args.shared_packages)
    else:
        parser.error('provide a new evidence path')
