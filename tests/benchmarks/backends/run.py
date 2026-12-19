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


def driver_ir(work, image, info, selected):
    # Leave the wrapper slots empty at emission time. Rebinding the slots
    # afterwards cannot redirect direct calls already embedded in the IR.
    replaced = {k.index for k in selected}
    functions = range(len(info['graph']['functions']))
    name = 'driver-' + '-'.join(map(str, sorted(replaced)))
    ir = work / f'{name}.ll'
    profile = work / f'{name}.tsv'
    profile.write_text('# ziran-native-counts-v1\n'
                       f"# image-sha256\t{info['sha256']}\nfunction_id\tentries\n" +
                       ''.join(f'{i}\t{int(i not in replaced)}\n' for i in functions))
    run('./ziran', 'emit-native', image, '-o', ir,
        env=dict(os.environ, ZIRAN_NATIVE_PROFILE=str(profile)))
    text = ir.read_text()
    slots = ','.join('ptr null' if i in replaced else f'ptr @fn_zx_{i}' for i in functions)
    if info['sha256'] not in text or f'@zx_bodies = hidden constant [{len(functions)} x ptr] [{slots}]' not in text:
        raise ValueError('candidate driver does not match the image and replacement slots')
    return ir


def headers(kernels):
    lines = []
    entries = []
    for pos, k in enumerate(kernels):
        n = k.index
        module, slot = k.binding or ('UINT32_MAX', 0)
        params = ['double, double', 'Scalar *, double, double',
                  'const unsigned char *, size_t, double, unsigned char *',
                  'void *, Effect *, Effect *, Effect *, Effect *, double, double'][k.kind]
        lines.extend([f'static ZxValue wrap_{n}(ZxRuntime *r, ZxValue closure, const ZxValue *a, size_t count) {{',
                      f'  return invoke(r, {pos}, closure, a, count);', '}',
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
                       'typedef double Effect(void *, double, double);\n' +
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


def original_controls(work, expected, runs):
    """Same math from source, separately from any lowering through ZX."""
    native, wasm = work / 'original', work / 'original.wasm'
    flags = ['-O2', '-ffp-contract=off', '-std=c99']
    run('clang-19', *flags, '-D_POSIX_C_SOURCE=200809L', HERE / 'original.c', '-o', native)
    run('clang-19', *flags, '--target=wasm32', '-nostdlib', '-ffreestanding',
        '-Wl,--no-entry,--export=workload,--export-memory', HERE / 'original.c', '-o', wasm)
    commands = {'native': [native], 'wasm': ['node', HERE / 'original.mjs', wasm]}
    results = {name: dict(sha256=digest(artifact), bytes=artifact.stat().st_size,
                          samples_ms=[], warm_ms=[])
               for name, artifact in [('native', native), ('wasm', wasm)]}
    for i in range(runs):
        for name in (list(commands) if i % 2 == 0 else reversed(commands)):
            elapsed, _ = measure([*commands[name], '200000', '2000', '1'], expected)
            results[name]['samples_ms'].append(elapsed)
    for name, command in commands.items():
        # Separate long-lived process. Discard five warmups after checking all outputs.
        _, times = measure([*command, '200000', '2000', str(runs + 5)], expected * (runs + 5))
        samples = list(map(float, times.splitlines()))
        if len(samples) != runs + 5 or min(samples) <= 0:
            raise ValueError(f'{name} invalid warm control timings')
        results[name]['warm_ms'] = samples[5:]
        results[name]['median_ms'] = statistics.median(results[name]['samples_ms'])
        results[name]['warm_median_ms'] = statistics.median(samples[5:])
    return results


def retirement(command, expected, tier):
    """Request removal in the callback while a return address is still live."""
    calls = int(expected.splitlines()[0])
    # Promotion starts at i=128. The first y=0,1,2 are i=155,156,157.
    # The recursive child of i=157 is the next compiled entry.
    cases = {'callback_throw': 28, 'visitor_throw': 29, 'before_reentry': 30,
             'inside_reentry': 31, 'shutdown': tier['promoted']}
    fields = ('cold', 'misses', 'promoted', 'callbacks', 'deferred', 'subsequent',
              'released_before_exit', 'live_at_shutdown')
    results = {}
    for name, ordinal in cases.items():
        env = dict(os.environ, ZX_PROBE_PROFILE='1', ZX_PROBE_RETIRE=str(ordinal))
        _, log = measure(command, expected, env)
        rows = [list(map(int, line.split('\t')[1:])) for line in log.splitlines()
                if line.startswith('retire\t')]
        final = name == 'shutdown'
        misses = tier['misses'] if final else 0
        after = calls - tier['cold'] - misses - ordinal
        if rows != [[tier['cold'], misses, ordinal, ordinal, int(name == 'before_reentry'),
                     after, int(not final), int(final)]]:
            raise ValueError(f'{name} retirement mismatch: {log}')
        results[name] = dict(zip(fields, rows[0]))
    return results


def characterize(work, report):
    """Keep collector measurements and tier-transition stress out of timings."""
    package = work / 'control'
    expected = ''.join(line + '\n' for line in report['output'])
    for mode, data in report['modes'].items():
        config = package / ('launch.json' if mode == 'control' else mode + '.json')
        command = [package / 'ziran-run', '--config', config]
        heap = work / (mode + '.heap.json')
        measure(command, expected, dict(os.environ, ZIRAN_HEAP_PROFILE=str(heap)))
        data['heap'] = json.loads(heap.read_text())
        if mode == 'adaptive':
            samples = []
            for _ in range(30):
                _, log = measure(command, expected, dict(os.environ, ZX_PROBE_PROFILE='1'))
                tier = [list(map(int, line.split('\t')[1:])) for line in log.splitlines()
                        if line.startswith('tier\t')]
                effects = [list(map(int, line.split('\t')[1:])) for line in log.splitlines()
                           if line.startswith('effects\t')]
                fixed = data['tier']
                if (len(tier) != 1 or len(tier[0]) != 5 or tier[0][3] < 1 or
                        tier[0][:3] != [fixed[k] for k in ('cold', 'misses', 'promoted')] or
                        tier[0][4] != fixed['code_bytes'] or effects != [list(data['effects'].values())]):
                    raise ValueError(f'adaptive stress mismatch: {log}')
                samples.append(tier[0][3])
            data['compile_samples_ns'] = samples
            data['retirement'] = retirement(command, expected, data['tier'])


def benchmark(work, args):
    target = Path(os.environ.get('CARGO_TARGET_DIR', work / 'cargo')).resolve()
    run('cargo', 'build', '--locked', '--release', '-j', '2', '--manifest-path',
        HERE / 'clif/Cargo.toml', '--target-dir', target)
    lib = target / 'release/libzx_backend_probe.so'
    library = ct.CDLL(str(lib))
    image = work / 'probe.zx'
    fixture = HERE / ('effects.ts' if args.effects else 'fixture.ts')
    run('./ziran', 'build', fixture, '-o', image)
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
    # Two pure scalar bodies, the private-helper caller (direct guarded calls
    # through a single image slot binding), the higher-order checked pointer
    # and the byte scan. Effect kernels always carry their module bindings.
    if sorted(k.kind for k in kernels) != ([3] if args.effects else [0, 0, 1, 1, 2]):
        raise ValueError(f'fixture coverage changed: {rejected}')
    package = work / 'control'
    start = time.perf_counter_ns()
    run('./ziran', 'package', image, '-o', package)
    package_ms = (time.perf_counter_ns() - start) / 1e6
    config = json.loads((package / 'launch.json').read_text())
    if digest(package / config['image']) != info['sha256']:
        raise ValueError('package or binding digest mismatch')
    control = work / 'control-runtime.o'
    run('clang-19', '-std=gnu11', '-O2', '-fPIC', '-fvisibility=hidden',
        '-DZIRAN_AOT', '-Dzx_bind_aot_v2=zx_bind_control', '-I', ROOT / 'src',
        '-c', ROOT / 'src/zx/compiled.c', '-o', control)
    runner = package / 'ziran-run'
    commands = {'control': [runner, '--config', package / 'launch.json']}
    report = dict(image=info['sha256'], runner=digest(runner), total=len(graph['functions']),
                  eligible=[k.index for k in kernels], rejected=rejected, jit_library_bytes=lib.stat().st_size,
                  control_package_ms=package_ms, modes={})
    shutil.copy2(lib, package / lib.name)
    report['functions'] = [dict(name=f['name'], module=graph['modules'][f['module']]['identity'])
                           for f in graph['functions']]
    engines = ['typed-c', 'llvm', 'clif', 'jit', 'adaptive' if args.effects else 'scan-only']
    drivers = {}
    for engine in engines:
        selected = [k for k in kernels if engine != 'scan-only' or k.kind == 2]
        ids = tuple(k.index for k in selected)
        if ids not in drivers:
            drivers[ids] = driver_ir(work, image, info, selected)
        ir = drivers[ids]
        (work / 'kernels.inc').write_text(headers(selected))
        start = time.perf_counter_ns()
        at_runtime = engine in ('jit', 'adaptive')
        extra = (['-DPROBE_JIT', '-Wl,-rpath,$ORIGIN', package / lib.name] if at_runtime else
                 objects(work, engine, HOST, selected, library))
        if engine == 'adaptive':
            extra.append('-DPROBE_ADAPTIVE')
        codegen = (time.perf_counter_ns() - start) / 1e6
        output = package / f'{engine}.so'
        run('clang-19', '-std=gnu11', '-O2', '-Wno-override-module', '-fPIC', '-fvisibility=hidden', '-shared',
            '-I', ROOT / 'src', '-I', work, HERE / 'adapter.c', control, ir,
            *extra, '-lm', '-o', output)
        launch = package / f'{engine}.json'
        launch.write_text(json.dumps(dict(config, aot=output.name)))
        commands[engine] = [runner, '--config', launch]
        report['modes'][engine] = {'object_ms': None if at_runtime else codegen,
                                   'driver_sha256': digest(ir), 'replaced': list(ids)}
    if args.arm:
        # Only the test oracle names fixture functions. Eligibility and lowering
        # are identical on both targets and independent of those names.
        aliases = [f"-D{graph['functions'][k.index]['name']}=kernel_{k.index}" for k in kernels]
        for engine in ('llvm', 'clif'):
            arm = work / f'{engine}-arm'
            obj = objects(work, engine, ARM, kernels, library)
            run('clang-19', '-target', ARM, '-nostdlib', '-static', '-fuse-ld=lld-19',
                '-O2', '-ffreestanding', *aliases, HERE / ('effects-arm.c' if args.effects else 'arm.c'),
                *obj, '-o', arm)
            run('qemu-aarch64', arm)
            report['modes'][engine]['arm_qemu_sha256'] = digest(arm)
    reference = fixture.read_text().replace('import { print } from "ziran";', 'const print = console.log;')
    if args.effects:
        reference = reference.replace('import { encodeHex } from "ziran/bytes/hex";',
                                      'const encodeHex = bytes => Buffer.from(bytes).toString("hex");')
    source = work / 'reference.mts'
    source.write_text(reference + '\nmain();\n')
    expected = run('node', source, capture=True).stdout
    report['output'] = expected.splitlines()
    build = Path(os.environ.get('BUILD_DIR') or ROOT / 'build')
    if not build.is_absolute():
        build = ROOT / build
    measure([build / 'ziran-run', image], expected)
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
        if not rows or rows[-1] != 'loaded\t0\t0':
            raise ValueError(f'{mode} incomplete execution profile: {rows}')
        if args.effects:
            entries = {int(i): int(c) for i, _, c in (row.split('\t') for row in rows[:-1])}
            calls, normal, errors, thrown, changed, nested = map(int, expected.splitlines()[:6])
            if (normal + errors + thrown != 20000 or calls != 20000 + nested or
                    not all((errors, thrown, changed, nested)) or entries[kernels[0].index] != calls):
                raise ValueError(f'{mode} callback or exception coverage changed')
            encoder = [i for i, fn in enumerate(report['functions'])
                       if fn['name'] == 'zx_bytes_encode_hex' and fn['module'].endswith('/bytes.c')]
            if len(encoder) != 1 or entries[encoder[0]] != calls + 1:
                raise ValueError(f'{mode} missing byte module calls: {rows}')
            if mode != 'control':
                actual = [list(map(int, line.split('\t')[1:])) for line in stderr.splitlines()
                          if line.startswith('effects\t')]
                allocations = calls
                reads = normal + nested
                if mode == 'adaptive':
                    # A nested visit uses the original closure even when its caller
                    # reached the portable body via a different callback.
                    baseline = [i for i in range(20000) if i < 128 or i % 41 == 0]
                    allocations -= len(baseline)
                    reads -= sum(i % 31 >= 2 for i in baseline)
                    thrown -= sum(i % 31 == 1 for i in baseline)
                    tier = [list(map(int, line.split('\t')[1:])) for line in stderr.splitlines()
                            if line.startswith('tier\t')]
                    if (len(tier) != 1 or tier[0][:3] != [128, changed, allocations] or
                            not 0 < tier[0][4] <= 4096 or tier[0][3] < 1):
                        raise ValueError(f'adaptive dispatch mismatch: {tier}')
                    report['modes'][mode]['tier'] = dict(zip(
                        ('cold', 'misses', 'promoted', 'compile_ns', 'code_bytes'), tier[0]))
                if actual != [[allocations, allocations, reads, thrown, (allocations + 256) // 257]]:
                    raise ValueError(f'{mode} incorrect effects: {actual}')
                report['modes'][mode]['effects'] = dict(zip(
                    ('allocations', 'callbacks', 'reads', 'throws', 'collections'), actual[0]))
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
    characterize(work, report)
    if args.originals:
        report['source_controls'] = original_controls(work, expected, args.runs)
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--arm', action='store_true', help='cross-check objects under qemu-aarch64')
    parser.add_argument('--originals', action='store_true', help='also run native C and original Wasm numeric controls')
    parser.add_argument('--effects', action='store_true', help='exercise reentry, mutation, GC and exceptions')
    parser.add_argument('--runs', type=int, default=12)
    parser.add_argument('--out', type=Path, required=True, help='fresh directory outside the checkout')
    args = parser.parse_args()
    if args.effects and args.originals:
        parser.error('--originals compares the numeric fixture only')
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
