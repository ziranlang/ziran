#!/usr/bin/env python3
"""Build the fixture once. Compare explicit, independently profiled execution modes."""
import argparse
import ctypes as ct
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess
import sys
import shutil
import time

sys.dont_write_bytecode = True
from lower import Unsupported, llvm, lower, typed_c

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
HOST = 'x86_64-unknown-linux-gnu'
ARM = 'aarch64-unknown-linux-gnu'


def run(*command, env=None, capture=False):
    return subprocess.run(command, cwd=ROOT, check=True, env=env, text=True,
                          stdout=subprocess.PIPE if capture else sys.stderr,
                          stderr=subprocess.PIPE if capture else None, timeout=600)


def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def headers(kernels):
    lines = []
    entries = []
    for pos, k in enumerate(kernels):
        n = k.index
        module, slot = k.binding or ('UINT32_MAX', 0)
        params = ['double, double', 'Scalar *, double, double',
                  'const unsigned char *, size_t, double, unsigned char *'][k.kind]
        lines.extend([f'static ZxValue wrap_{n}(ZxRuntime *r, ZxValue closure, const ZxValue *a, size_t count) {{',
                      f'  (void)closure; return invoke(r, {pos}, a, count);', '}',
                      '#ifdef PROBE_JIT', f'static const Step steps_{n}[] = {{'])
        lines.extend('  {' + ','.join(map(str, step)) + '},' for step in k.steps)
        lines.extend(['};', '#else', f'extern double kernel_{n}({params});', '#endif'])
        entries.extend([f'  {{{n}, {k.kind}, {module}, {slot}, wrap_{n},', '#ifdef PROBE_JIT',
                        f'   NULL, steps_{n}, {len(k.steps)},', '#else',
                        f'   (void *)kernel_{n}, NULL, 0,', '#endif', '   NULL, 0},'])
    return '\n'.join(lines + ['static Kernel kernels[] = {'] + entries + ['};', ''])


def objects(work, engine, target, kernels, library):
    prefix = work / f'{engine}-{target}'
    if engine in ('typed-c', 'scan-only'):
        src = prefix.with_suffix('.c')
        src.write_text('#include <stdint.h>\n#include <string.h>\n' +
                       '\n'.join(typed_c(k) for k in kernels) + '\n')
        obj = prefix.with_suffix('.o')
        run('clang-19', '-std=c99', '-O2', '-ffp-contract=off', '-fPIC', '-c', src, '-o', obj)
        return [obj]
    if engine == 'llvm':
        ir = prefix.with_suffix('.ll')
        ir.write_text('declare i64 @llvm.fptoui.sat.i64.f64(double)\n' +
                      '\n'.join(llvm(k) for k in kernels) + '\n')
        obj = prefix.with_suffix('.o')
        run('clang-19', '-target', target, '-Wno-override-module', '-O2', '-fPIC', '-c', ir, '-o', obj)
        return [obj]
    compile_fn = library.probe_compile
    compile_fn.restype = ct.c_int
    compile_fn.argtypes = [ct.c_uint32, ct.c_uint32, ct.c_void_p, ct.c_size_t, ct.c_char_p,
                           ct.c_char_p, ct.POINTER(ct.c_void_p), ct.POINTER(ct.c_void_p)]
    result = []
    for k in kernels:
        obj = work / f'{prefix.name}-{k.index}.o'
        steps = ((ct.c_uint32 * 5) * len(k.steps))(*(tuple(row) for row in k.steps))
        if not compile_fn(k.index, k.kind, steps, len(k.steps), target.encode(), os.fsencode(obj),
                          ct.byref(ct.c_void_p()), ct.byref(ct.c_void_p())):
            raise RuntimeError(f'Cranelift rejected function {k.index}')
        result.append(obj)
    return result


def measure(command, expected, env=None):
    start = time.perf_counter_ns()
    result = run(*command, env=env, capture=True)
    elapsed = (time.perf_counter_ns() - start) / 1e6
    if result.stdout != expected:
        raise ValueError((command, result.stdout, expected))
    return elapsed, result.stderr


def benchmark(work, args):
    target = Path(os.environ.get('CARGO_TARGET_DIR', work / 'cargo')).resolve()
    run('cargo', 'build', '--locked', '--release', '-j', '2', '--manifest-path',
        HERE / 'clif/Cargo.toml', '--target-dir', target)
    lib = target / 'release/libzx_backend_probe.so'
    library = ct.CDLL(str(lib))
    image = work / 'probe.zx'
    run('./ziran', 'build', HERE / 'fixture.ts', '-o', image)
    info = json.loads(run('./ziran', 'inspect', image, '--graph', capture=True).stdout)
    if info['sha256'] != digest(image):
        raise ValueError('inspector digest mismatch')
    graph = info['graph']
    kernels, rejected = [], {}
    for n, fn in enumerate(graph['functions']):
        try:
            kernels.append(lower(n, fn, graph['signatures'][fn['signature']]))
        except Unsupported as exc:
            rejected[n] = str(exc)
    if sorted(k.kind for k in kernels) != [0, 0, 1, 1, 2]:
        raise ValueError(f'fixture coverage changed: {rejected}')
    package = work / 'control'
    cc = work / 'capture-cc'
    cc.write_text('''#!/bin/sh
set -eu
for arg do
  case "$arg" in */bindings.c|*/functions-*.c) cp "$arg" "$(dirname "$0")/";; esac
done
exec clang-19 "$@"
''')
    cc.chmod(0o700)
    start = time.perf_counter_ns()
    run('./ziran', 'package', image, '-o', package, env=dict(os.environ, CC=str(cc)))
    package_ms = (time.perf_counter_ns() - start) / 1e6
    config = json.loads((package / 'launch.json').read_text())
    if digest(package / config['image']) != info['sha256'] or info['sha256'] not in (work / 'bindings.c').read_text():
        raise ValueError('package or binding digest mismatch')
    runner = package / 'ziran-run'
    commands = {'control': [runner, '--config', package / 'launch.json']}
    report = dict(image=info['sha256'], runner=digest(runner), total=len(graph['functions']),
                  eligible=[k.index for k in kernels], rejected=rejected, jit_library_bytes=lib.stat().st_size,
                  control_package_ms=package_ms, modes={})
    shutil.copy2(lib, package / lib.name)
    for engine in ('typed-c', 'scan-only', 'llvm', 'clif', 'jit'):
        selected = [k for k in kernels if engine != 'scan-only' or k.kind == 2]
        (work / 'kernels.inc').write_text(headers(selected))
        start = time.perf_counter_ns()
        extra = (['-DPROBE_JIT', '-Wl,-rpath,$ORIGIN', package / lib.name] if engine == 'jit' else
                 objects(work, engine, HOST, selected, library))
        codegen = (time.perf_counter_ns() - start) / 1e6
        output = package / f'{engine}.so'
        run('clang-19', '-std=gnu11', '-O1', '-fPIC', '-fvisibility=hidden', '-shared',
            '-I', ROOT / 'src', '-I', work, HERE / 'adapter.c', *sorted(work.glob('functions-*.c')),
            *extra, '-lm', '-o', output)
        launch = package / f'{engine}.json'
        launch.write_text(json.dumps(dict(config, aot=output.name)))
        commands[engine] = [runner, '--config', launch]
        report['modes'][engine] = {'object_ms': None if engine == 'jit' else codegen}
    if args.arm:
        # Only the test oracle names fixture functions. Eligibility and lowering
        # are identical on both targets and independent of those names.
        aliases = [f"-D{graph['functions'][k.index]['name']}=kernel_{k.index}" for k in kernels]
        for engine in ('llvm', 'clif'):
            arm = work / f'{engine}-arm'
            obj = objects(work, engine, ARM, kernels, library)
            run('clang-19', '-target', ARM, '-nostdlib', '-static', '-fuse-ld=lld-19',
                '-O2', '-ffreestanding', *aliases, HERE / 'arm.c', *obj, '-o', arm)
            run('qemu-aarch64', arm)
            report['modes'][engine]['arm_qemu_sha256'] = digest(arm)
    reference = (HERE / 'fixture.ts').read_text().split('\n', 1)[1]
    source = work / 'reference.mts'
    source.write_text('const print = console.log;\n' + reference + '\nmain();\n')
    expected = run('node', source, capture=True).stdout
    report['output'] = expected.splitlines()
    measure([ROOT / 'build/ziran-run', image], expected)
    measure(['node', 'tests/coverage/portable.ts', image], expected)
    for mode, command in commands.items():
        profile = work / f'{mode}.tsv'
        _, stderr = measure(command, expected, dict(os.environ, ZIRAN_EXECUTION_PROFILE=str(profile),
                                                    ZX_PROBE_PROFILE='1'))
        counts = {int(row[1]): int(row[2]) for line in stderr.splitlines()
                  if (row := line.split('\t'))[0] == 'probe'}
        required = {k.index for k in kernels if mode != 'scan-only' or k.kind == 2}
        if mode != 'control' and (set(counts) != required or not all(counts.values())):
            raise ValueError(f'{mode} missing entries: {counts}')
        so = package / json.loads(command[-1].read_text())['aot']
        rows = profile.read_text().splitlines()[1:]
        if any(int(row.split('\t')[1]) for row in rows):
            raise ValueError(f'{mode} interpreted entries: {rows}')
        report['modes'].setdefault(mode, {}).update(bytes=so.stat().st_size, sha256=digest(so),
                                                     wrappers=counts, profile=rows, samples_ms=[])
    modes = list(commands)
    for i in range(args.runs):
        for mode in modes[i % len(modes):] + modes[:i % len(modes)]:
            elapsed, _ = measure(commands[mode], expected)
            report['modes'][mode]['samples_ms'].append(elapsed)
    for row in report['modes'].values():
        row['median_ms'] = statistics.median(row['samples_ms'])
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--arm', action='store_true', help='cross-check objects under qemu-aarch64')
    parser.add_argument('--runs', type=int, default=12)
    parser.add_argument('--out', type=Path, required=True, help='fresh directory outside the checkout')
    args = parser.parse_args()
    work = args.out.resolve()
    if work.is_relative_to(ROOT) or args.runs < 1:
        parser.error('use an external output directory and positive run count')
    work.mkdir(mode=0o700)
    try:
        result = benchmark(work, args)
    except subprocess.CalledProcessError as exc:
        if exc.stderr:
            print(exc.stderr, file=sys.stderr)
        raise
    (work / 'report.json').write_text(json.dumps(result, indent=2) + '\n')
    for mode, row in result['modes'].items():
        print(mode, row['median_ms'], 'ms', row['wrappers'])
