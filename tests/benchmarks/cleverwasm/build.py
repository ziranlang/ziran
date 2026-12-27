"""Build each trusted wasm.fyi and cleverWASM fixture as an independent ZX01 package."""
import argparse
import hashlib
import json
import os
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import runpy
import shlex
import shutil
import struct
import subprocess
import sys
from time import monotonic_ns

from adapt import adapt
from budget import execute, failure, MemoryExceeded

ROOT = Path(__file__).resolve().parents[3]
EXTERNAL_CASES = {'calls/host-to-wasm': 0, 'calls/wasm-to-host': 1}


def external_contract(case, driver):
    if case['id'] not in EXTERNAL_CASES or len(case['args']) != 1:
        raise ValueError('Expected an explicit external-call fixture')
    argument = case['args'][0]
    if type(argument) is not int or not 0 <= argument <= 0xffffffff:
        raise ValueError('External-call argument must be uint32')
    return dict(kind='public-zx-call-v1', case_id=case['id'], wasm_sha256=case['sha256'],
                export=case['export'], argument=argument, calls=8, warmups=3, samples=5,
                imported=EXTERNAL_CASES[case['id']],
                host_calls_per_sample=argument if EXTERNAL_CASES[case['id']] else 0,
                driver='zx-host', driver_sha256=digest(driver))


def runner_recipe(plan):
    """Read the CLI cache command from make's dry run without executing shell text."""
    commands = [line.strip() for line in plan.replace('\\\n', ' ').replace(';', '\n').splitlines()
                if line.strip().startswith('python3 tools/compiler-cache.py ')]
    if len(commands) != 1:
        raise ValueError('Expected exactly one CLI cache command')
    words = shlex.split(commands[0])
    if len(words) < 6 or words[3] != '$output' or words.count('--') != 1 or words.count('--link') != 1:
        raise ValueError('Unexpected CLI cache command')
    begin, end = words.index('--'), words.index('--link')
    if not (5 < begin < end < len(words) - 1) or words[begin + 1:end].count('src/zx/main.c') != 1:
        raise ValueError('Expected exactly one CLI runner main')
    return dict(compiler=shlex.join(words[4:5]), flags=shlex.join(words[5:begin]),
                sources=shlex.join(words[begin + 1:end]), link=shlex.join(words[end + 1:]))


def build_external_host(work, cpu, *, root=ROOT):
    """Build the real host from the normal CLI recipe with only main replaced.

    Called in refresh's canonical source capture window. This creates its own
    cache outside Git and captures the actual transitive preprocessing closure.
    """
    # Make matches targets literally. The runtime exports an absolute BUILD_DIR,
    # but both the canonical build and its dry run request relative build/ targets.
    query = ['make', '-s', '-j1', '-Bn', '--no-print-directory', 'BUILD_DIR=build', 'build/ziran-run']
    def read_recipe():
        plan = execute(query, cwd=root, phase='external host recipe', timeout=45).stdout
        return runner_recipe(plan.decode())
    recipe = read_recipe()
    compiler, flags = shlex.split(recipe['compiler']), shlex.split(recipe['flags'])
    sources = shlex.split(recipe['sources'])
    sources[sources.index('src/zx/main.c')] = str(Path(__file__).with_name('zx-host.c'))
    tool = Path(shutil.which(compiler[0]) or compiler[0]).resolve()
    tool_sha = digest(tool)
    def dependencies():
        output = execute([*compiler, *flags, '-M', '-MT', 'external-host', *sources],
                         cwd=root, phase='external host dependencies', timeout=45).stdout
        names = set()
        for line in output.decode().replace('\\\n', ' ').splitlines():
            if line.strip():
                names.update(shlex.split(line.split(':', 1)[1]))
        paths = [Path(name) if Path(name).is_absolute() else root / name for name in names]
        paths.extend([root / 'Makefile', root / 'tools/compiler-cache.py'])
        return {str(path.resolve()): digest(path) for path in paths}
    before = dependencies()
    inputs = work / 'external-host-inputs'
    inputs.mkdir()
    for name, expected in before.items():
        source = Path(name)
        relative = source.relative_to(root) if source.is_relative_to(root) else Path('absolute') / source.relative_to('/')
        destination = inputs / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, destination)
        if digest(destination) != expected:
            raise ValueError('External host input changed while copying: ' + name)
    command = ['taskset', '-c', str(cpu), sys.executable, root / 'tools/compiler-cache.py',
               work / 'external-host-cache', work / 'zx-host', *compiler, *flags,
               '--', *sources, '--link', *shlex.split(recipe['link'])]
    process = execute(command, cwd=root, phase='external host build', timeout=300)
    if dependencies() != before or digest(tool) != tool_sha:
        raise ValueError('External host source, header or tool changed during build')
    if read_recipe() != recipe:
        raise ValueError('External host build recipe changed during build')
    captured = {str(p.relative_to(inputs)): digest(p) for p in inputs.rglob('*') if p.is_file()}
    receipt = dict(recipe=recipe, query=query, command=list(map(str, command)),
                   compiler=str(tool), compiler_sha256=tool_sha, dependencies=before,
                   captured_inputs=captured, driver_sha256=digest(work / 'zx-host'),
                   resources=process.resources)
    (work / 'external-host.json').write_text(json.dumps(receipt, indent=2) + '\n')
    return receipt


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


def check_image(image):
    with image.open('rb') as stream:
        header = stream.read(16)
    if len(header) != 16:
        raise ValueError('Truncated ZX01 header')
    magic, revision, size, features = struct.unpack('<4sIII', header)
    # Compact instructions, blocks and text are mandatory. Only the parents
    # and lines tables may additionally be present (docs/zx/image.md).
    if (magic != b'ZX01' or revision not in (1, 2) or size != image.stat().st_size
            or features not in (7, 23, 39, 55)):
        raise ValueError('Unexpected image format')
    return size


def compile_zx(command, seconds):
    return execute(['prlimit', '--core=0', '--', *command],
                   phase='ZX01 build' if seconds == 45 else 'AOT package', timeout=seconds)


def package(work, case, directory, *, external=False):
    directory.mkdir()
    c = directory / 'guest.c'
    image = directory / 'bench.zx'
    compiler = work / 'ziran-compile'
    stage = 'wasm2c'
    resources = {}
    contract = None
    try:
        if external:
            contract = external_contract(case, work / 'zx-host')
        start = monotonic_ns()
        translated_process = execute(['wasm2c', '-n', 'guest', work / case['wasm'], '-o', c],
                                     phase=stage, timeout=45)
        resources[stage] = translated_process.resources
        stage = 'adapter'
        source = directory / 'bench.c'
        source.write_text(adapt(c, case, external=external))
        translated = monotonic_ns()
        stage = 'ZX01 build'
        resources[stage] = compile_zx([compiler, 'build', source, '--target', 'zx', '-o', image], 45).resources
        compiled = monotonic_ns()
        if external:
            stage = 'external image graph'
            inspected = execute([compiler, 'inspect', image, '--graph'], phase=stage, timeout=45)
            resources[stage] = inspected.resources
            (directory / 'graph.json').write_bytes(inspected.stdout)
            graph_image_sha256 = digest(image)
        check_image(image)
        stage = 'AOT package'
        packaging = monotonic_ns()
        resources[stage] = compile_zx([compiler, 'package', image, '-o', directory / 'app'], 600).resources
        packaged = monotonic_ns()
        result = {'image_bytes': image.stat().st_size, 'resources': resources,
                'phases_ms': {'translate': (translated - start) / 1e6,
                              'compile': (compiled - translated) / 1e6,
                              'package': (packaged - packaging) / 1e6}}
        if contract:
            if digest(image) != graph_image_sha256:
                raise ValueError('External image changed after graph capture')
            result['execution_contract'] = contract
            result['graph_sha256'] = digest(directory / 'graph.json')
            result['graph_image_sha256'] = graph_image_sha256
            result['source_sha256'] = digest(source)
        return result
    except ValueError as error:
        return {'error': str(error), 'phase': stage, 'resources': resources}
    except subprocess.CalledProcessError as error:
        (directory / 'diagnostic').write_bytes((error.stderr or b'')[-4096:])
        resources[stage] = getattr(error, 'resources', {})
        return {'error': stage + (' memory allowance exceeded' if isinstance(error, MemoryExceeded) else ' failed'),
                'phase': stage, **failure(error), 'resources': resources}
    except subprocess.TimeoutExpired as error:
        (directory / 'diagnostic').write_bytes((error.stderr or b'')[-4096:])
        resources[stage] = getattr(error, 'resources', {})
        return {'error': stage + ' timeout', 'phase': stage, **failure(error), 'resources': resources}


def main(work, *, inputs_only=False):
    os.chdir(ROOT)
    os.environ.update(ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(ROOT / 'build'), MAKEFLAGS='-j1')
    rows = list(cases(work))
    if len(rows) != 162 or len({c['id'] for c in rows}) != len(rows):
        raise ValueError('Unexpected benchmark corpus')
    (work / 'cases.json').write_text(json.dumps(rows))
    if inputs_only:
        print(f'Prepared {len(rows)} unique workloads for refresh.py')
        return
    subprocess.run(['make', '-s', '-j1', 'BUILD_DIR=build', 'build/ziran-compile', 'build/ziran-run'], check=True)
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
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('work', type=Path)
    parser.add_argument('--inputs-only', action='store_true', help='Stop before building Ziran artifacts')
    args = parser.parse_args()
    main(args.work.resolve(), inputs_only=args.inputs_only)
