"""Build each trusted wasm.fyi and cleverWASM fixture as an independent ZX04 package."""
import hashlib
import json
import os
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import runpy
import shutil
import struct
import subprocess
import sys
from time import monotonic_ns

from adapt import adapt

ROOT = Path(__file__).resolve().parents[3]


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def cases(work):
    core = work / 'core'
    core.mkdir(exist_ok=True)
    upstream = runpy.run_path(str(work / 'upstream/bench_latest/run.py'))
    for name, export, arg, wat, result in upstream['workloads']():
        target = core / (name + '.wasm')
        source = target.with_suffix('.wat')
        source.write_text(wat)
        subprocess.run(['wat2wasm', source, '-o', target], check=True)
        yield dict(id='core/' + name, export=export, args=[arg], expected=[str(result)],
                   wasm=str(target.relative_to(work)), sha256=digest(target), family='core')
    base = work / 'suite/corpora'
    for row in json.loads((base / 'manifest.json').read_text())['workloads']:
        path = base / row['wasm']
        if digest(path) != row['sha256']:
            raise ValueError(row['id'])
        yield dict(row, wasm=str(path.relative_to(work)))


def compile_zx(command, seconds):
    # Time out the entire toolchain together.
    subprocess.run(['timeout', '-k', '3', str(seconds), 'prlimit',
                    '--core=0', '--', *command], check=True, capture_output=True)


def package(work, case, directory):
    directory.mkdir()
    c = directory / 'guest.c'
    image = directory / 'bench.zx'
    compiler = work / 'ziran-compile'
    stage = 'wasm2c'
    try:
        start = monotonic_ns()
        subprocess.run(['wasm2c', '-n', 'guest', work / case['wasm'], '-o', c],
                       timeout=45, check=True, capture_output=True)
        stage = 'adapter'
        source = directory / 'bench.c'
        source.write_text(adapt(c, case))
        translated = monotonic_ns()
        stage = 'ZX04 build'
        compile_zx([compiler, 'build', source, '--target', 'zx', '-o', image], 45)
        compiled = monotonic_ns()
        with image.open('rb') as stream:
            header = stream.read(16)
        if header != struct.pack('<4sIII', b'ZX04', 4, image.stat().st_size, 0):
            raise ValueError('Unexpected image format')
        stage = 'AOT package'
        packaging = monotonic_ns()
        compile_zx([compiler, 'package', image, '-o', directory / 'app'], 300)
        packaged = monotonic_ns()
        return {'image_bytes': image.stat().st_size,
                'phases_ms': {'translate': (translated - start) / 1e6,
                              'compile': (compiled - translated) / 1e6,
                              'package': (packaged - packaging) / 1e6}}
    except ValueError as error:
        return {'error': str(error)}
    except subprocess.CalledProcessError as error:
        (directory / 'diagnostic').write_bytes(error.stderr[:4096])
        return {'error': stage + (' timeout' if error.returncode == 124 else ' failed')}
    except subprocess.TimeoutExpired:
        return {'error': stage + ' timeout'}


def main(work):
    os.chdir(ROOT)
    os.environ.update(ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(ROOT / 'build'), MAKEFLAGS='-j1')
    rows = list(cases(work))
    if len(rows) != 162 or len({c['id'] for c in rows}) != len(rows):
        raise ValueError('Unexpected benchmark corpus')
    (work / 'cases.json').write_text(json.dumps(rows))
    subprocess.run(['make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run'], check=True)
    for name in ['ziran-compile', 'ziran-run']:
        shutil.copy2(ROOT / 'build' / name, work)
    (work / 'revision.json').write_text(json.dumps({
        'base': subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip(),
        'modified': bool(subprocess.check_output(['git', 'status', '--short', '--', 'src', 'Makefile'])),
        'compiler': digest(work / 'ziran-compile'), 'runner': digest(work / 'ziran-run')}))
    (work / 'zx').mkdir()
    def build_one(pair):
        i, case = pair
        directory = work / 'zx' / str(i)
        result = package(work, case, directory)
        (directory / 'build.json').write_text(json.dumps(result))
        print(i, case['id'], result, flush=True)

    with ThreadPoolExecutor(max_workers=int(os.environ.get('JOBS', '1'))) as pool:
        list(pool.map(build_one, enumerate(rows)))


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve())
