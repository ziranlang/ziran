"""Run a serial direct control and GDB diagnostic in a coordinated app window."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import resource
import runpy
import subprocess as sp
import tempfile

HERE = Path(__file__).resolve().parent
sampler = runpy.run_path(str(HERE / 'gdb-callgraph.py'))
BIN, SHA, ROOT, digest, sample = (sampler[k] for k in ('BIN', 'SHA', 'ROOT', 'digest', 'sample'))
bench = runpy.run_path(str(HERE / 'encode-measure.py'))
APPS, manifest = bench['APPS'], bench['manifest']


def compile_app(entry, work, debug):
    project = entry.parent
    env = dict(PATH=os.environ['PATH'], HOME=os.environ['HOME'], LC_ALL='C',
               ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(BIN.parent), DEBUGINFOD_URLS='',
               XDG_CACHE_HOME=str(work / 'cache'), TMPDIR=str(work), ZIRAN_C99_CACHE='0',
               ZIRAN_COMPILER_PROFILE='0', MAKEFLAGS='-j1', ZIRAN_BUILD_JOBS='1',
               OMP_NUM_THREADS='1', OPENBLAS_NUM_THREADS='1')
    sp.run([BIN, 'install'], cwd=project, env=env, stdout=sp.DEVNULL, check=True, timeout=90)
    deps = Path('ziran/projects') / hashlib.sha256(os.fsencode(ROOT)).hexdigest() / 'dependencies'
    cache = Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache')
    for include in (cache / deps).glob('*/zx-reference-*.inc'):
        target = work / 'cache' / deps / include.parent.name / include.name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.symlink_to(include)
    image = work / 'out.zx'
    command = [BIN, 'build', entry, '--target', 'zx', '-o', image]
    if debug:
        graph = sample(command, project, env, work)
    else:
        sp.run(command, cwd=project, env=env, stdout=sp.DEVNULL, check=True, timeout=60)
        graph = None
    sp.run([BIN, 'inspect', image], cwd=ROOT, env=env, stdout=sp.DEVNULL, check=True, timeout=30)
    return dict(image_sha256=digest(image), size=image.stat().st_size, graph=graph)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('case', choices=APPS)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    entry = APPS[args.case] / 'app.tsx'
    if args.output.exists() or digest(BIN) != SHA:
        parser.error('require a new destination and the frozen compiler')
    inputs = manifest({args.case: entry})
    tools = [Path(__file__), HERE / 'gdb-callgraph.py', HERE / 'gdb-callgraph-agent.py']
    result = dict(valid=False, unscored=True, case=args.case, compiler_sha256=SHA,
                  inputs=inputs, tools={p.name: digest(p) for p in tools})
    try:
        for key in ('control', 'sampled'):
            with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
                result[key] = compile_app(entry, Path(tmp), key == 'sampled')
            if manifest({args.case: entry}) != inputs or digest(BIN) != SHA:
                raise ValueError('changed inputs')
        if result['control']['image_sha256'] != result['sampled']['image_sha256']:
            raise ValueError('image mismatch')
        if result['sampled']['graph']['samples'] < 10:
            raise ValueError('insufficient samples')
        result['valid'] = True
    except Exception as exc:
        result['error'] = type(exc).__name__
        raise
    finally:
        result['max_child_rss_kib'] = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
        with args.output.open('x') as stream:
            json.dump(result, stream, separators=(',', ':'))
            stream.write('\n')
    print(args.case, result['sampled']['graph']['conservation'], result['max_child_rss_kib'])


if __name__ == '__main__':
    main()
