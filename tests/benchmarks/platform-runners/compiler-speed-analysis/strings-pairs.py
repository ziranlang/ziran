"""Matched private C99 parser controls; stream the old unit from Git, never rebuild shared outputs.

Both parsers link against the same current compiler/frontend archives. Temporary objects
and executables are removed. Package caches are private and warm, C99 caching disabled.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import runpy
import shlex
import subprocess as sp
import tempfile
import time

HERE = Path(__file__).resolve().parent
A = runpy.run_path(str(HERE/'allocation-profile.py'))
P, H, ROOT, BIN = (A[k] for k in ('P', 'H', 'ROOT', 'BIN'))
REPO = ROOT/'src/compiler'
SOURCE = REPO/'frontends/c99/parser.c'
REVISION = 'd5f3073570f93c8ddc2f9148b302e80a7ba7dc79'


def identity():
    return dict(allocation=A['identity'](), driver=A['digest'](Path(__file__)),
                parser=A['digest'](SOURCE), runner=A['digest'](ROOT/'build/ziran-run'),
                fixtures={p.name: A['digest'](p) for p in
                          (HERE/'strings-check.py', *(SOURCE.parent/'tests'/name for name in
                           ('check.py', 'main.c', 'static_values.c', 'adjacent_strings.c')))})


def build(work, result):
    env = P['environment'](work)
    current = sp.check_output(['git', '-C', REPO, 'show', REVISION+':frontends/c99/parser.c'], timeout=10)
    old = sp.check_output(['git', '-C', REPO, 'show', REVISION+'^:frontends/c99/parser.c'], timeout=10)
    if len(current) > 1024*1024 or len(old) > 1024*1024 or current != SOURCE.read_bytes():
        raise ValueError('unexpected canonical parser or source size')
    result['parser_sources'] = dict(candidate=hashlib.sha256(current).hexdigest(),
                                  original=hashlib.sha256(old).hexdigest(), revision=REVISION)
    flags = ['cc', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-DZIRAN_NATIVE', '-Isrc', '-I./src']
    members, historical = work/'members', work/'historical'
    members.mkdir()
    historical.mkdir()
    candidate, original = members/'parser.o', historical/'parser.o'
    A['command']([*flags, '-c', SOURCE.relative_to(ROOT), '-o', candidate], ROOT, env, {}, timeout=30)
    member = sp.check_output(['ar', 'p', BIN.parent/'libziran-c99.a', 'parser.o'], timeout=10)
    if hashlib.sha256(member).hexdigest() != A['digest'](candidate):
        raise ValueError('current parser object does not reproduce production archive member')
    for unit in ('lexer', 'preproc', 'types', 'lower'):
        (members/(unit+'.o')).write_bytes(sp.check_output(
            ['ar', 'p', BIN.parent/'libziran-c99.a', unit+'.o'], timeout=10))
    archive = work/'libziran-c99.a'
    A['command'](['ar', 'rcs', archive, *(members/(name+'.o') for name in
                 ('lexer', 'preproc', 'parser', 'types', 'lower'))], ROOT, env, {}, timeout=10)
    if A['digest'](archive) != A['digest'](BIN.parent/'libziran-c99.a'):
        raise ValueError('private reconstructed frontend archive differs from production')
    # Source flows through a bounded pipe; no historical source checkout/file is created.
    producer = ['git', '-C', str(REPO), 'show', REVISION+'^:frontends/c99/parser.c']
    consumer = [*flags, '-iquote', str(SOURCE.parent), '-x', 'c', '-', '-c', '-o', str(original)]
    A['command'](['bash', '-o', 'pipefail', '-c', shlex.join(producer)+' | '+shlex.join(consumer)],
                 ROOT, env, {}, timeout=30)
    A['command'](['ar', 'rcs', archive, original], ROOT, env, {}, timeout=10)
    metadata = H['CACHE']/H['PROJECT']/'compiler/compiler.json'
    data = json.loads(metadata.read_text())
    paths = {}
    for mode in ('candidate', 'original'):
        libraries = ['-Wl,--whole-archive', metadata.parent/'compiler.a', '-Wl,--no-whole-archive',
                     *(archive if mode == 'original' and name == 'c99' else
                       BIN.parent/f'libziran-{name}.a' for name in
                       ('java', 'c99', 'lua', 'python', 'typescript')), '-lm']
        binary = work/mode
        A['command']([*data['config'][0], '-o', binary, *libraries], ROOT, env, {}, timeout=30)
        paths[mode] = binary
    if A['digest'](paths['candidate']) != A['digest'](BIN):
        raise ValueError('candidate private link does not reproduce production binary')
    result['production_reproduced'] = True
    result['binaries'] = {k: A['digest'](v) for k, v in paths.items()}
    return paths


def fixtures(paths, work, result):
    checks = runpy.run_path(str(HERE/'strings-check.py'))
    package = checks['PACKAGE']
    result['fixtures'] = {}
    env = P['environment'](work)
    for name, source, oracle in runpy.run_path(str(checks['CHECK']))['FIXTURES']:
        expected = oracle(package, work)
        images = []
        for mode, binary in paths.items():
            image = work/(mode+'-'+name+'.zx')
            A['command']([binary, 'build', package/source, '--target', 'zx', '-o', image],
                         ROOT, env, {}, timeout=60)
            A['command']([BIN, 'inspect', image], ROOT, env, {}, timeout=20)
            actual = sp.check_output([checks['RUNNER'], image], env=env, cwd=ROOT, timeout=20)
            if len(actual) > 8192 or actual.decode() != expected:
                raise ValueError('fixture execution differs from native oracle')
            images.append(A['digest'](image))
        if images[0] != images[1]:
            raise ValueError('fixture images differ between parsers')
        result['fixtures'][name] = dict(image_sha256=images[0], oracle_matches=True)


def app(case, paths, work, before, result, pairs):
    project = H['APPS'][case]
    sources, refs = H['sources'](project), H['references']()
    result.update(sources=sources, references=refs, rows=[])
    env = P['environment'](work)
    A['command']([BIN, 'install'], project, env, {}, timeout=90)
    for relative in refs:
        dest = work/'cache'/relative
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.symlink_to(H['CACHE']/relative)
    image = work/'out.zx'
    expected = None
    for pair in range(-1, pairs):
        # The initial pair warms private package/syntax caches, and is retained but unscored.
        order = ('original', 'candidate') if pair % 2 == 0 else ('candidate', 'original')
        for mode in order:
            row = dict(pair=pair, mode=mode, scored=pair >= 0)
            result['rows'].append(row)
            start = time.perf_counter_ns()
            A['command']([paths[mode], 'build', project/'app.tsx', '--target', 'zx', '-o', image],
                         project, env, row, timeout=60)
            row['wall_ns'] = time.perf_counter_ns()-start
            row['image_sha256'] = A['digest'](image)
            row['image_bytes'] = image.stat().st_size
            A['command']([BIN, 'inspect', image], ROOT, env, {}, timeout=20)
            expected = expected or row['image_sha256']
            if row['image_sha256'] != expected:
                raise ValueError('application images differ')
        if H['sources'](project) != sources or H['references']() != refs or identity() != before:
            raise ValueError('app, references, shared compiler or archive drift')
    result['images_match'] = True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('case', choices=('breeze', 'practice'))
    parser.add_argument('output', type=Path)
    parser.add_argument('--pairs', type=int, default=7, choices=range(1, 8))
    args = parser.parse_args()
    if args.output.exists():
        parser.error('require a new destination')
    before = identity()
    result = dict(valid=False, identity=before, capture={})
    try:
        with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
            work = Path(tmp)
            paths = build(work, result)
            checkdir, appdir = work/'fixtures', work/'app'
            checkdir.mkdir()
            appdir.mkdir()
            fixtures(paths, checkdir, result)
            app(args.case, paths, appdir, before, result['capture'], args.pairs)
            if identity() != before:
                raise ValueError('final compiler, frontend or tool drift')
            result['valid'] = True
    except Exception as exc:
        result['error_category'] = type(exc).__name__
        raise
    finally:
        A['publish'](args.output, result)
    print(args.case, args.pairs, 'matched parser pairs accepted; all images exact')


if __name__ == '__main__':
    main()
