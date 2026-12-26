"""Measure held-type work on the same cold controls as type-layout.py."""
import argparse
import hashlib
import json
import subprocess as sp
import tempfile
from pathlib import Path
import runpy

HERE = Path(__file__).resolve().parent
T = runpy.run_path(str(HERE / 'type-layout.py'))
HEADER = 'src/compiler/semantics/checking/held_types.h'

def freeze_pair(baseline='2465546', instrument=None):
    # Recreate the baseline with the same frontend archives as the candidate.
    h, root, work, digest = (T[k] for k in ('H', 'ROOT', 'WORK', 'digest'))
    archive = h['CACHE'] / h['PROJECT'] / 'compiler/compiler.a'
    metadata = json.loads(archive.with_suffix('.json').read_text())
    unit = 'src/compiler/semantics/checking/check.c'
    member = unit.replace('/', '-') + '.o'
    candidate = work / 'candidate'
    original = work / 'original'
    original.mkdir(parents=True)
    T['freeze']('candidate', HEADER)
    identity = json.loads((candidate / 'identity.json').read_text())
    if metadata['digest'] != digest(archive):
        raise ValueError('archive changed')
    cc = metadata['config'][0]
    libraries = [T['BIN'].parent / f'libziran-{name}.a' for name in
                 ('java', 'c99', 'lua', 'python', 'typescript')]
    members = sp.check_output(['ar', 't', archive], text=True).splitlines()
    if len(set(members)) != len(members) or any(Path(n).name != n for n in members):
        raise ValueError('unexpected archive structure')
    repo = root / 'src/compiler'
    old = sp.check_output(['git', '-C', repo, 'show', f'{baseline}:semantics/checking/held_types.h'])
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        sp.run(['ar', 'x', archive], cwd=tmp, check=True)
        objects = [Path(tmp) / name for name in members]
        check = Path(tmp) / member
        reference = digest(check)
        for folder, header in ((candidate, (root / HEADER).read_bytes()), (original, old)):
            source = (root / unit).read_bytes().split(b'#include "held_types.h"')[0] + header
            sp.run([*cc, '-iquote', str(Path(unit).parent), '-include', '/dev/stdin', '-c', unit, '-o', check],
                   input=source, cwd=root, check=True, timeout=60)
            if folder == candidate and digest(check) != reference:
                raise ValueError('checker object mismatch')
            for mode in ('control', 'metered'):
                extra = [HERE / 'allocation-meter.c', '-Wl,--wrap=source_alloc,--wrap=source_free'] if mode == 'metered' else []
                binary = Path(tmp) / mode if folder == candidate else folder / mode
                sp.run([*cc, '-o', binary, *extra, *objects, *libraries, '-lm'], cwd=root, check=True, timeout=60)
                if folder == candidate and digest(binary) != digest(candidate / mode):
                    raise ValueError('candidate link mismatch')
            if instrument:
                # Keep profiles separate from both the control and the arena meter.
                source = (root / unit).read_bytes().split(b'#include "held_types.h"')[0] + instrument(header.decode())
                sp.run([*cc, '-iquote', str(Path(unit).parent), '-include', '/dev/stdin', '-c', unit, '-o', check],
                       input=source, cwd=root, check=True, timeout=60)
                sp.run([*cc, '-o', folder / 'profile', *objects, *libraries, '-lm'],
                       cwd=root, check=True, timeout=60)
    if digest(archive) != metadata['digest'] or digest(T['BIN']) != identity['binary']:
        raise ValueError('production drift')
    identity.update(binary=digest(original / 'control'), header=hashlib.sha256(old).hexdigest())
    T['A']['publish'](original / 'identity.json', identity)


def calls(output, fixture='held-lazy-calls.ts', expected='v2\nv!\nv2\nfixed\n'):
    data = {}
    source = HERE / fixture
    for mode in T['MODES']:
        binary = T['WORK'] / mode / 'control'
        with tempfile.TemporaryDirectory(dir=T['WORK']) as tmp:
            folder = Path(tmp)
            env = T['P']['environment'](folder)
            image = folder / 'calls.zx'
            T['command']([binary, 'build', source, '--target', 'zx', '-o', image], T['ROOT'], env, {})
            T['command']([binary, 'inspect', image], T['ROOT'], env, {})
            actual = sp.check_output([T['BIN'].parent / 'ziran-run', image], env=env, text=True, timeout=30)
            if actual != expected:
                raise ValueError(actual)
            data[mode] = dict(image=T['digest'](image), output=actual)
    if data['original'] != data['candidate']:
        raise ValueError('calls differ')
    T['A']['publish'](output, data)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('freeze', 'calls', 'fixtures', 'practice', 'breeze'))
    parser.add_argument('output', nargs='?', type=Path)
    args = parser.parse_args()
    if args.action == 'freeze':
        freeze_pair()
    elif not args.output or args.output.exists():
        parser.error('provide a new output path')
    elif args.action == 'calls':
        calls(args.output)
    elif args.action == 'fixtures':
        T['fixtures'](args.output)
    else:
        T['measure'](args.action, args.output, True)
