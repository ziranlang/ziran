"""Private matched controls for allocation-free structural builtin checks."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import shlex
import subprocess as sp
import tempfile

HERE = Path(__file__).resolve().parent
S = runpy.run_path(str(HERE/'strings-pairs.py'))
A, P, H, ROOT, BIN = (S[k] for k in ('A', 'P', 'H', 'ROOT', 'BIN'))
REPO = ROOT/'src/compiler'
SOURCE = REPO/'codegen/lower.c'
PREIMAGE = '180004a'


def identity():
    return dict(base=A['identity'](), driver=A['digest'](Path(__file__)),
                sources={str(p.relative_to(REPO)): A['digest'](p) for p in
                         (SOURCE, REPO/'semantics/types/types.c',
                          REPO/'semantics/types/member_values.h', REPO/'core/frontend.h',
                          REPO/'tools/builtin-members.c')})


def build(work, result):
    metadata = H['CACHE']/H['PROJECT']/'compiler/compiler.json'
    data = json.loads(metadata.read_text())
    archive = metadata.parent/'compiler.a'
    env = P['environment'](work)
    member = 'src-compiler-codegen-lower.c.o'
    obj = work/member
    flags = data['config'][0]
    A['command']([*flags, '-c', SOURCE.relative_to(ROOT), '-o', obj], ROOT, env, {}, timeout=60)
    production = sp.check_output(['ar', 'p', archive, member], timeout=10)
    if hashlib.sha256(production).hexdigest() != A['digest'](obj):
        raise ValueError('current lowering object does not reproduce production')
    producer = ['git', '-C', str(REPO), 'show', PREIMAGE+':codegen/lower.c']
    old = sp.check_output(producer, timeout=10)
    result['original_lower_sha256'] = hashlib.sha256(old).hexdigest()
    consumer = [*flags, '-iquote', str(SOURCE.parent), '-x', 'c', '-', '-c', '-o', str(obj)]
    A['command'](['bash', '-o', 'pipefail', '-c', shlex.join(producer)+' | '+shlex.join(consumer)],
                 ROOT, env, {}, timeout=60)
    private = work/'compiler.a'
    private.write_bytes(archive.read_bytes())
    A['command'](['ar', 'rcs', private, obj], ROOT, env, {}, timeout=10)
    paths = {}
    for mode in ('candidate', 'original'):
        binary = work/mode
        libraries = ['-Wl,--whole-archive', archive if mode == 'candidate' else private,
                     '-Wl,--no-whole-archive', *(BIN.parent/f'libziran-{name}.a' for name in
                       ('java', 'c99', 'lua', 'python', 'typescript')), '-lm']
        A['command']([*flags, '-o', binary, *libraries], ROOT, env, {}, timeout=30)
        paths[mode] = binary
    if A['digest'](paths['candidate']) != A['digest'](BIN):
        raise ValueError('private candidate does not reproduce production')
    result['production_reproduced'] = True
    result['binaries'] = {k: A['digest'](v) for k, v in paths.items()}
    # Include method-table identifiers and absent names; construct signatures as
    # the oracle rather than teaching the test a second membership predicate.
    names = {'constructor', 'valueOf', 'toString', 'toLocaleString', 'hasOwnProperty',
             'propertyIsEnumerable', 'isPrototypeOf', 'toFixed', 'toPrecision',
             'toExponential', 'length', 'missing', '01', '0', '[Symbol.iterator]'}
    for path in (REPO/'semantics/types/member_values.h', REPO/'core/string_api.h'):
        names.update(re.findall(r'\b[A-Za-z_][A-Za-z_0-9]*\b', path.read_text()))
    names.update('missing_'+str(i) for i in range(256))
    fixture = work/'fixture'
    A['command']([*flags, '-o', fixture, REPO/'tools/builtin-members.c',
                 '-Wl,--start-group', archive,
                 *(BIN.parent/f'libziran-{name}.a' for name in
                   ('java', 'c99', 'lua', 'python', 'typescript')),
                 '-Wl,--end-group', '-lm'], ROOT, env, {}, timeout=30)
    result['fixture'] = sp.check_output([fixture], input='\n'.join(sorted(names)).encode(),
                                      env=env, timeout=30).decode().strip()
    return paths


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
            appdir = work/'app'
            appdir.mkdir()
            S['app'].__globals__['identity'] = identity
            S['app'](args.case, paths, appdir, before, result['capture'], args.pairs)
            if identity() != before:
                raise ValueError('final compiler or source drift')
            result['valid'] = True
    except Exception as exc:
        result['error_category'] = type(exc).__name__
        raise
    finally:
        A['publish'](args.output, result)
    print(args.case, args.pairs, 'matched builtin membership pairs; images exact')


if __name__ == '__main__':
    main()
