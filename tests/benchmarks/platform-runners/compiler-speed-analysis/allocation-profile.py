"""Attribute retained arena bytes using private links of the existing archive; no rebuild."""
import argparse
import json
import os
from pathlib import Path
import runpy
import subprocess as sp
import tempfile

HERE = Path(__file__).resolve().parent
P = runpy.run_path(str(HERE/'memory-profile.py'))
H, ROOT, BIN, digest, command, publish = (P[k] for k in ('H', 'ROOT', 'BIN', 'digest', 'command', 'publish'))


def identity():
    return dict(base=P['dependencies'](), tools={p.name: digest(p) for p in
                (Path(__file__), HERE/'allocation-meter.c', HERE/'allocation-fixture.c')})


def validate(row, binary):
    assert row['valid'] and 0 < row['free_calls'] <= 8192
    assert 0 < row['largest_used'] <= row['largest_capacity'] <= 1 << 30
    assert len(row['callers']) <= 8192
    totals = dict(calls=0, requested=0, rounded=0)
    symbols = sp.check_output(['nm', '-n', '-S', '--defined-only', binary], text=True, timeout=10)
    assert len(symbols) < 2*1024*1024
    ranges = []
    for line in symbols.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[2] in ('t', 'T'):
            start, size = int(parts[0], 16), int(parts[1], 16)
            if size:
                ranges.append((start, start+size, parts[3]))
    callers = []
    for offset, count, requested, rounded in row['callers']:
        assert offset > 0 and count > 0 and 0 <= requested <= rounded
        assert rounded-requested < count*16
        names = sorted({name for start, end, name in ranges if start <= offset-1 < end})
        assert names
        totals['calls'] += count
        totals['requested'] += requested
        totals['rounded'] += rounded
        callers.append(dict(offset=offset, symbols=names, calls=count,
                            requested=requested, rounded=rounded))
    assert totals['calls'] <= row['wrapped_calls']
    assert totals['rounded'] <= row['largest_used']
    row['attributed'] = totals
    row['unattributed_rounded'] = row['largest_used']-totals['rounded']
    row['resolved_callers'] = sorted(callers, key=lambda r: (-r['rounded'], r['offset']))
    return row


def link(work, fixture):
    metadata = H['CACHE']/H['PROJECT']/'compiler/compiler.json'
    data = json.loads(metadata.read_text())
    archive = metadata.parent/'compiler.a'
    cc = ['cc', '-std=c11', '-O2', '-fPIE', '-pie', '-Wall', '-Wextra', '-Werror']
    env = P['environment'](work)
    paths = {}
    for mode in ('control', 'metered'):
        binary = work/mode
        argv = cc if fixture else data['config'][0]
        extra = [HERE/'allocation-fixture.c'] if fixture else []
        if mode == 'metered':
            extra += [HERE/'allocation-meter.c', '-Wl,--wrap=source_alloc,--wrap=source_free']
        if fixture:
            libraries = [archive, '-lm']
        else:
            libraries = ['-Wl,--whole-archive', archive, '-Wl,--no-whole-archive',
                         *(BIN.parent/f'libziran-{name}.a' for name in
                           ('java', 'c99', 'lua', 'python', 'typescript')), '-lm']
        command([*argv, '-o', binary, *extra, *libraries], ROOT, env, {}, timeout=30)
        paths[mode] = binary
    if not fixture and digest(paths['control']) != digest(BIN):
        raise ValueError('private control relink differs from frozen production binary')
    return paths


def fixture(work, result):
    paths = link(work, True)
    env = P['environment'](work)
    outputs = {}
    for mode, binary in paths.items():
        output = work/(mode+'.txt')
        extra = {'ZIRAN_ALLOCATION_REPORT': str(work/'allocations.json')} if mode == 'metered' else {}
        metrics = result[mode+'_metrics'] = {}
        command([binary, output], ROOT, dict(env, **extra), metrics, timeout=10)
        outputs[mode] = output.read_bytes()
    row = result['meter'] = json.loads((work/'allocations.json').read_text())
    validate(row, paths['metered'])
    assert outputs['control'] == outputs['metered'] == b'ok\n'
    assert row['free_calls'] == 4 and row['wrapped_calls'] == 9
    assert (row['largest_chunks'], row['largest_used'], row['largest_capacity']) == (4, 1184176, 1507344)
    assert row['attributed'] == dict(calls=7, requested=1184115, rounded=1184160)
    assert row['unattributed_rounded'] == 16
    assert len(row['resolved_callers']) == 1 and row['resolved_callers'][0]['symbols'] == ['fixture_phase']
    result['outputs_match'] = True


def app(case, work, result):
    paths = link(work, False)
    project = H['APPS'][case]
    result['sources'] = H['sources'](project)
    result['references'] = H['references']()
    result['private_binaries'] = {k: digest(p) for k, p in paths.items()}
    for mode, binary in paths.items():
        folder = work/(mode+'-data')
        folder.mkdir()
        env = P['environment'](folder)
        command([BIN, 'install'], project, env, {}, timeout=90)
        for relative in result['references']:
            target = folder/'cache'/relative
            target.parent.mkdir(parents=True, exist_ok=True)
            target.symlink_to(H['CACHE']/relative)
        image = folder/'out.zx'
        extra = {'ZIRAN_ALLOCATION_REPORT': str(folder/'allocations.json')} if mode == 'metered' else {}
        metrics = result[mode] = {}
        command([binary, 'build', project/'app.tsx', '--target', 'zx', '-o', image], project,
                dict(env, **extra), metrics, timeout=60)
        if mode == 'metered':
            result['meter'] = json.loads((folder/'allocations.json').read_text())
            validate(result['meter'], binary)
        command([BIN, 'inspect', image], ROOT, env, {}, timeout=30)
        metrics.update(image_sha256=digest(image), image_bytes=image.stat().st_size)
        if H['sources'](project) != result['sources'] or H['references']() != result['references']:
            raise ValueError('app/transitive inputs changed')
    assert result['control']['image_sha256'] == result['metered']['image_sha256']
    result['images_match'] = True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=('fixture', 'breeze', 'practice'))
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error('require a new destination')
    before = identity()
    result = dict(valid=False, unscored=True, identity=before, capture={})
    try:
        with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
            work = Path(tmp)
            if args.mode == 'fixture':
                fixture(work, result['capture'])
            else:
                receipt = json.loads((HERE/'allocation-fixture.json').read_text())
                if not receipt['valid'] or receipt['identity'] != before:
                    raise ValueError('fixture and frozen production identity differ')
                app(args.mode, work, result['capture'])
            if identity() != before:
                raise ValueError('archive, binary, allocator, frontend or tool drift')
            result['valid'] = True
    except Exception as exc:
        result['error_category'] = type(exc).__name__
        raise
    finally:
        publish(args.output, result)
    print(args.mode, 'allocation attribution valid; unscored')


if __name__ == '__main__':
    main()
