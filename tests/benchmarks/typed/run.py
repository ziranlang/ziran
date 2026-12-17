"""Freeze and compare Linux ZX01 tools on checked C99, JS, TS and Lua inputs."""
import argparse
from collections import Counter
import csv
import hashlib
import json
import os
from pathlib import Path
import shutil
from statistics import median
import subprocess
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCES = [HERE / x for x in ('words.c', 'signed-div.c', 'consumer.lua', 'edges.js', 'guest.tsx', 'host.ts')]
SOURCES += [HERE.parent / 'backends' / x for x in ('fixture.ts', 'effects.ts')]
ENV = {k: v for k, v in os.environ.items() if not k.startswith('ZIRAN_')}


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def run(*cmd, env=ENV, expected=None):
    start = time.perf_counter_ns()
    output = subprocess.check_output(cmd, env=env, timeout=180, cwd=ROOT)
    elapsed = (time.perf_counter_ns() - start) / 1e6
    if expected is None:
        return output
    if output != expected:
        raise ValueError(f'{cmd}: expected {expected[-300:]!r}, got {output[-300:]!r}')
    return elapsed


def signed_div_reference():
    def i32(value):
        return (value + 2**31) % 2**32 - 2**31

    values = (-2147483648, -2147483647, -65537, -3, -1, 0, 1, 3, 65537, 2147483647)
    pairs = [(x, y) for x in values for y in values if y]
    state = 0x80000000
    for _ in range(1000):
        state = (state * 1664525 + 1013904223) % 2**32
        x = i32(state)
        state = (state * 1664525 + 1013904223) % 2**32
        pairs.append((x, i32(state | 1)))
    rows = []
    for x, y in pairs:
        quotient = abs(x) // abs(y)
        if (x < 0) != (y < 0):
            quotient = -quotient
        # Form the remainder before wrapping the overflow quotient to i32.
        rows.append(f'{x} {y} {i32(quotient)} {x - quotient * y}\n')
    return ''.join(rows).encode()


def references(folder):
    exe = folder / 'reference'
    run('clang-19', '-Wall', '-Wextra', '-Werror', '-std=c99', '-O2', HERE / 'words.c', '-o', exe)
    words = run(exe)
    answers = {'words': words, 'consumer': b''.join(words.splitlines(True)[-2:]),
               'signed-div': signed_div_reference()}
    for source in SOURCES:
        if source.stem not in ('edges', 'fixture', 'effects'):
            continue
        text = source.read_text().replace('import { print } from "ziran";', 'const print = console.log;')
        text = text.replace('import { encodeHex } from "../../../modules/bytes/hex";',
                            'const encodeHex = bytes => Buffer.from(bytes).toString("hex");')
        program = folder / 'reference.mts'
        program.write_text(text + '\nmain();\n')
        answers[source.stem] = run('node', program)
    # Independent unsigned 32-bit implementation of the two stateful guest replies.
    replies = []
    for value in (1, 2):
        buf = bytearray(256)
        for i in range(100000):
            value = ((value << 5) ^ (value >> 2) ^ buf[i & 255] ^ i) & 0xffffffff
            buf[i & 255] = value & 255
        replies.append(str(value).encode() + b'/' + words.splitlines(True)[-1])
    answers['host'] = b''.join(replies)
    return answers


def inputs():
    return {str(path.relative_to(ROOT)): digest(path) for path in SOURCES}


def artifacts(folder):
    return {str(p.relative_to(folder)): digest(p) for p in sorted(folder.rglob('*'))
            if p.is_file() and (p.suffix in ('.zx', '.so', '.expected', '.wasm', '.mjs') or
                                p.name in ('launch.json', 'portable.json', 'ziran-run', 'ziran-compile'))}


def invocation(folder, name, mode, guest=None):
    env = dict(ENV, PATH='')
    if name == 'host':
        image = (guest or folder) / 'guest.zx'
        env.update(TYPED_GUEST=str(image), TYPED_DIGEST=digest(image))
    config = folder / name / ('launch.json' if mode == 'aot' else 'portable.json')
    return [folder / 'ziran-run', '--config', config], env


def profile(folder, name, mode, graph):
    path = folder / f'{name}-{mode}.tsv'
    cmd, env = invocation(folder, name, mode)
    run(*cmd, env=dict(env, ZIRAN_EXECUTION_PROFILE=str(path)),
        expected=(folder / f'{name}.expected').read_bytes())
    with path.open() as stream:
        entries = list(csv.DictReader(stream, delimiter='\t'))
    good, bad = ('compiled', 'interpreted') if mode == 'aot' else ('interpreted', 'compiled')
    counts = {}
    for row in entries:
        if int(row[bad]):
            raise ValueError(f'{name} {mode}: unexpected {bad} entry')
        if not int(row[good]):
            continue
        function = graph['functions'][int(row['function_id'])]
        module = graph['modules'][function['module']]['identity']
        record = counts.setdefault(module, {'bodies': 0, 'calls': 0})
        record['bodies'] += 1
        record['calls'] += int(row[good])
    if not counts:
        raise ValueError(f'No {good} calls for {name}')
    return counts


def provider_files(name):
    return '/providers/' in name or name.endswith(('/launch.json', '/portable.json'))


def provider_contract(path):
    launch = json.loads(path.read_text())
    for library in launch['libraries']:
        del library['path']
    return launch


def copy_frozen(source, folder, files):
    for name, sha in files.items():
        target = folder / name
        target.parent.mkdir(exist_ok=True, parents=True)
        shutil.copy2(source / name, target)
        if digest(target) != sha:
            raise ValueError(f'Frozen artifact changed: {name}')


def prepare(sdk, folder, images, aot_root, providers):
    folder.mkdir()
    env = dict(ENV, ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(ROOT / 'build'), MAKEFLAGS='-j1',
               ZIRAN_ZX01_AOT_CACHE='0')
    for tool in ['ziran-compile', 'ziran-run']:
        shutil.copy2(sdk / tool, folder)
    compiler = folder / 'ziran-compile'
    helper = aot_root / 'src/zx/compiled.c'
    meta = dict(inputs=inputs(), helper=digest(helper), programs={})
    if images:
        control = verify(images)
        if meta['inputs'] != control['inputs']:
            raise ValueError('Frozen inputs differ')
        if digest(folder / 'ziran-run') != control['artifacts']['ziran-run']:
            raise ValueError('Backend comparison requires the same runner')
        meta['image_compiler'] = control.get('image_compiler', control['artifacts']['ziran-compile'])
        frozen = {k: v for k, v in control['artifacts'].items()
                  if k not in ('ziran-compile', 'ziran-run') and not k.endswith('/program.so')}
        if providers:
            reference = verify(providers)
            if (reference['inputs'] != meta['inputs'] or
                    reference['artifacts']['ziran-run'] != digest(folder / 'ziran-run')):
                raise ValueError('Provider comparison requires the same inputs and runner')
            for name in frozen:
                if name.endswith('/launch.json'):
                    if provider_contract(images / name) != provider_contract(providers / name):
                        raise ValueError(f'Provider contract changed: {name}')
            copy_frozen(providers, folder, {k: v for k, v in reference['artifacts'].items()
                                            if provider_files(k)})
            frozen = {k: v for k, v in frozen.items() if not provider_files(k)}
        copy_frozen(images, folder, frozen)
        expected = {p.stem: p.read_bytes() for p in folder.glob('*.expected')}
    else:
        expected = references(folder)
        for entry, worker in [('portable.ts', 'portable.mjs'), ('standards/lua-portable.ts', 'lua.mjs')]:
            run('node', '--input-type=module', '-e',
                'import { freezeWorker } from "./tests/coverage/freeze.ts"; '
                'freezeWorker(process.cwd(), process.argv[1], process.argv[2]);',
                ROOT / 'tests/coverage' / entry, folder / worker, env=env)
    for source in SOURCES:
        name = source.stem
        image = folder / f'{name}.zx'
        if not images:
            run(compiler, 'build', source, '--target', 'zx', '-o', image, env=env)
        saved = json.loads(run(compiler, 'inspect', image, '--graph', env=env))
        if saved['format'] != 'ZX01' or saved['version'] != 4 or saved['sha256'] != digest(image):
            raise ValueError(f'Invalid image: {name}')
        graph = saved['graph']
        ops = [i for f in graph['functions'] for b in f['blocks'] for i in b['instructions']]
        record = meta['programs'][name] = dict(size=image.stat().st_size, instructions=len(ops),
                                               i32=Counter(i['op'] for i in ops if i['type'] == 'i32'))
        if name == 'guest':
            continue  # No native artifact, provider or package for the child.
        package = folder / name
        if images:
            run(compiler, 'build', image, '--target', 'aot', '-o', package / 'program.so',
                env=dict(env, ZIRAN_ROOT=str(aot_root)))
        else:
            run(compiler, 'package', image, '-o', package, env=env)
        launch = json.loads((package / 'launch.json').read_text())
        if digest(package / launch['image']) != saved['sha256']:
            raise ValueError(f'Package changed {name}')
        del launch['aot']
        (package / 'portable.json').write_text(json.dumps(launch))
        (folder / f'{name}.expected').write_bytes(expected[name])
        for mode in ('portable', 'aot'):
            record[mode] = profile(folder, name, mode, graph)
        if name != 'host':
            if name == 'consumer':
                if not images:
                    run(compiler, 'build', image, '--target', 'web', '-o', folder / 'web', env=env)
                run('node', folder / 'lua.mjs', image, folder / 'web-native-module.mjs',
                    expected=expected[name])
            else:
                run('node', folder / 'portable.mjs', image, expected=expected[name])
        print(name, len(expected[name].splitlines()), 'lines verified', flush=True)
    if inputs() != meta['inputs'] or digest(helper) != meta['helper']:
        raise ValueError('Inputs changed during preparation')
    meta['artifacts'] = artifacts(folder)
    (folder / 'manifest.json').write_text(json.dumps(meta, indent=2) + '\n')


def verify(folder):
    manifest = json.loads((folder / 'manifest.json').read_text())
    if manifest['artifacts'] != artifacts(folder):
        raise ValueError(f'Artifact drift: {folder}')
    return manifest


def measure(before, after, output, cpu):
    os.sched_setaffinity(0, {cpu})
    sides = {'before': before, 'after': after}
    reports = {key: verify(folder) for key, folder in sides.items()}
    if reports['before']['inputs'] != reports['after']['inputs']:
        raise ValueError('Source mismatch')
    rows = []
    for name in ('words', 'consumer', 'fixture', 'effects', 'host'):
        expected = (before / f'{name}.expected').read_bytes()
        if expected != (after / f'{name}.expected').read_bytes():
            raise ValueError(f'Reference changed: {name}')
        for mode in (('portable',) if name == 'host' else ('portable', 'aot')):
            # Hold the host, providers and runner fixed while swapping only the guest image.
            calls = {key: invocation(before if name == 'host' else folder, name, mode, folder)
                     for key, folder in sides.items()}
            samples = {key: [] for key in sides}
            for i in range(9):
                for side in (sides if i % 2 == 0 else reversed(sides)):
                    cmd, env = calls[side]
                    samples[side].append(run(*cmd, env=env, expected=expected))
            medians = {key: median(times) for key, times in samples.items()}
            ratio = medians['after'] / medians['before']
            print(name, mode, medians, ratio, flush=True)
            rows.append(dict(case=name, mode=mode, ms=samples, median_ms=medians, after_over_before=ratio))
    for folder in sides.values():
        verify(folder)
    output.write_text(json.dumps(dict(cpu=cpu, manifests=reports, rows=rows), indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='action', required=True)
    build = commands.add_parser('prepare')
    build.add_argument('sdk', type=Path)
    build.add_argument('folder', type=Path)
    build.add_argument('--images', type=Path, help='Repackage verified control images unchanged')
    build.add_argument('--providers', type=Path, help='Reuse verified Linux providers with --images')
    build.add_argument('--aot-root', type=Path, help='SDK helper source tree for --images')
    bench = commands.add_parser('measure')
    bench.add_argument('before', type=Path)
    bench.add_argument('after', type=Path)
    bench.add_argument('output', type=Path)
    bench.add_argument('--cpu', type=int, default=max(os.sched_getaffinity(0)))
    args = parser.parse_args()
    if args.action == 'prepare':
        if (args.aot_root or args.providers) and not args.images:
            parser.error('--aot-root and --providers require --images')
        prepare(args.sdk.resolve(), args.folder.resolve(), args.images,
                (args.aot_root or ROOT).resolve(), args.providers)
    else:
        measure(args.before.resolve(), args.after.resolve(), args.output, args.cpu)
