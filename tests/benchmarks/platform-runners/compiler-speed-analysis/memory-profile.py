"""Private arena fixture and coordinated, frozen-binary memory diagnostics. See memory.md."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import runpy
import shutil
import signal
import subprocess as sp
import tempfile

HERE = Path(__file__).resolve().parent
H = runpy.run_path(str(HERE/'held-app.py'))
ROOT, BIN, digest, command, publish = (H[k] for k in ('ROOT', 'BIN', 'digest', 'command', 'publish'))
AGENT = HERE/'memory-agent.py'
FIXTURE = HERE/'memory-fixture.c'


def environment(work):
    return dict(PATH=os.environ['PATH'], HOME=os.environ['HOME'], LC_ALL='C',
                ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(BIN.parent), TMPDIR=str(work),
                XDG_CACHE_HOME=str(work/'cache'), DEBUGINFOD_URLS='', ZIRAN_C99_CACHE='0',
                ZIRAN_COMPILER_PROFILE='0', MAKEFLAGS='-j1', ZIRAN_BUILD_JOBS='1',
                OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1')


def dependencies():
    meta = H['CACHE']/H['PROJECT']/'compiler/compiler.json'
    data = json.loads(meta.read_text())
    archive = meta.parent/'compiler.a'
    if digest(archive) != data['digest']:
        raise ValueError('compiler archive metadata mismatch')
    unit = data['units']['src/compiler/core/arena.c']
    for path, expected in unit.items():
        if digest(ROOT/path) != expected:
            raise ValueError('allocator dependency changed since archive build')
    with BIN.open('rb') as stream:
        header = stream.read(20)
    if header[:6] != b'\x7fELF\x02\x01' or header[16:20] != b'\x03\x00\x3e\x00':
        raise ValueError('requires Linux x86-64 ELF PIE')
    return {'allocator_inputs': unit, 'compiler': digest(BIN), 'metadata': digest(meta),
            'archive': digest(archive),
            'frontends': {p.name: digest(p) for p in sorted(BIN.parent.glob('libziran-*.a'))},
            'host_tools': {name: digest(Path(shutil.which(name))) for name in ('cc', 'gdb')},
            'tools': {p.name: digest(p) for p in [Path(__file__), AGENT, FIXTURE,
                       HERE/'held-app.py', HERE/'held-diagnostic-test.py',
                       HERE/'held-diagnostic.py', HERE/'encode-measure.py']}}


def debug(args, cwd, env, work, layout, phases, evidence):
    report = work/'memory.json'
    argv = ['gdb', '-nx', '-q', '-batch', '-iex', 'set auto-load off',
            '-iex', 'set debuginfod enabled off', '-iex', 'set index-cache enabled off',
            '-ex', 'source '+str(AGENT), '--args', *map(str, args)]
    metrics = {}
    if ctypes.CDLL(None).prctl(36, 1, 0, 0, 0):
        raise RuntimeError('cannot supervise debugger descendants')
    try:
        command(argv, cwd, dict(env, MEMORY_REPORT=str(report),
                MEMORY_LAYOUT=json.dumps(layout), MEMORY_PHASES=json.dumps(phases)), metrics, timeout=60)
    finally:
        while children := Path('/proc/thread-self/children').read_text().split():
            for pid in map(int, children):
                try:
                    os.kill(pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                os.waitpid(pid, 0)
        evidence['pipeline_diagnostic_metrics'] = metrics
        if report.exists() and report.stat().st_size <= 512*1024:
            evidence.update(json.loads(report.read_text()))
    if report.stat().st_size > 512*1024:
        raise ValueError('report overflow')
    result = json.loads(report.read_text())
    if not result.get('valid'):
        raise ValueError('invalid debugger report')
    result['pipeline_diagnostic_metrics'] = metrics
    return result


def fixture(work):
    binary = work/'fixture'
    env = environment(work)
    metrics = {}
    flags = ['-std=c11', '-O2', '-fno-inline', '-fomit-frame-pointer',
             '-fasynchronous-unwind-tables', '-fPIE', '-pie', '-Wall', '-Wextra', '-Werror']
    command(['cc', *flags, str(FIXTURE), '-o', str(binary)], ROOT, env, metrics, timeout=20)
    layout = json.loads(sp.check_output([binary, '--layout'], env=env, timeout=5))
    if layout != dict(arena_head=0, header=64, align=16):
        raise ValueError('unexpected host allocator layout')
    control, sampled = work/'control.txt', work/'sampled.txt'
    command([binary, control], ROOT, env, {}, timeout=5)
    negatives = {}
    for name, rejected_layout, rejected_phases in (
            ('missing_boundary', layout, ['absent_memory_fixture_boundary']),
            ('wrong_layout', dict(layout, header=32), ['fixture_phase'])):
        folder = work/name
        folder.mkdir()
        evidence = negatives[name] = {}
        try:
            debug([binary, folder/'unexpected.txt'], ROOT, env, folder,
                  rejected_layout, rejected_phases, evidence)
        except H['Rejected']:
            if evidence.get('valid') is not False:
                raise ValueError('missing negative-case evidence')
        else:
            raise ValueError('invalid diagnostic accepted')
        if (folder/'unexpected.txt').exists():
            raise ValueError('invalid diagnostic executed fixture')
    graph = debug([binary, sampled], ROOT, env, work, layout, ['fixture_phase'], {})
    expected = dict(calls=2, chunks=4, used=1184160, capacity=1249664,
                    maximum_used=1184160, maximum_capacity=1249664)
    valid = not (graph['free_calls'] != 2 or graph['chunks_walked'] != 4 or
            graph['arena_release_totals'] != {'fixture_phase': expected} or
            [r['boundary'] for r in graph['boundaries']] !=
            ['fixture_phase.entry', 'source_free.fixture_phase.entry',
             'source_free.fixture_phase.return', 'fixture_phase.return'] or
            graph['boundaries'][1]['arena'] != dict(chunks=4, used=1184160,
                capacity=1249664, slack=65504, headers=256) or
            control.read_bytes() != b'ok\n' or sampled.read_bytes() != control.read_bytes())
    return dict(valid=valid, unscored=True, layout=layout, fixture=graph,
                output_sha256=digest(control), sampled_sha256=digest(sampled),
                expected=expected, negatives=negatives, build_metrics=metrics, flags=flags)


def app(case, work, layout, result):
    project = H['APPS'][case]
    before = H['sources'](project)
    refs = H['references']()
    result.update(case=case, sources=before, references=refs)
    for mode in ('control', 'diagnostic'):
        folder = work/mode
        folder.mkdir()
        env = environment(folder)
        command([BIN, 'install'], project, env, {}, timeout=90)
        for relative in refs:
            source = H['CACHE']/relative
            target = folder/'cache'/relative
            target.parent.mkdir(parents=True, exist_ok=True)
            target.symlink_to(source)
        image = folder/'out.zx'
        argv = [BIN, 'build', project/'app.tsx', '--target', 'zx', '-o', image]
        metrics = {}
        row = result[mode] = {}
        if mode == 'control':
            row['command_metrics'] = metrics
            command(argv, project, env, metrics, timeout=60)
        else:
            debug(argv, project, env, folder, layout,
                  ['compile_source', 'frontend_link', 'zx_encode_graph'], row)
        command([BIN, 'inspect', image], ROOT, env, {}, timeout=30)
        row.update(image_sha256=digest(image), image_bytes=image.stat().st_size)
        if H['sources'](project) != before or H['references']() != refs:
            raise ValueError('app or transitive source/reference drift')
    if result['control']['image_sha256'] != result['diagnostic']['image_sha256']:
        raise ValueError('image mismatch')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=('fixture', 'breeze', 'practice'))
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error('destination must be new')
    before = dependencies()
    result = dict(valid=False, unscored=True, identity=before)
    try:
        with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
            work = Path(tmp)
            if args.mode == 'fixture':
                result['capture'] = fixture(work)
                if not result['capture']['valid']:
                    raise ValueError('fixture census, boundaries or output mismatch')
            else:
                receipt = json.loads((HERE/'memory-fixture.json').read_text())
                if not receipt['valid'] or receipt['identity']['allocator_inputs'] != before['allocator_inputs']:
                    raise ValueError('fixture allocator identity mismatch')
                for name in ('memory-agent.py', 'memory-fixture.c', 'memory-profile.py'):
                    if receipt['identity']['tools'][name] != before['tools'][name]:
                        raise ValueError('fixture tool changed')
                result['capture'] = {}
                app(args.mode, work, receipt['capture']['layout'], result['capture'])
            if dependencies() != before:
                raise ValueError('compiler, allocator or tools changed')
            result['valid'] = True
    except Exception as exc:
        result['error_category'] = type(exc).__name__
        raise
    finally:
        publish(args.output, result)
    print(args.mode, 'valid; diagnostic only')


if __name__ == '__main__':
    main()
