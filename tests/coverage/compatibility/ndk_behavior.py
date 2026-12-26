"""Compare finite C99 math calls with the NDK's x86-64 static implementations."""

from hashlib import sha256
import math
import os
from pathlib import Path
import platform
from statistics import median
import struct
import subprocess
import tempfile
from time import perf_counter_ns

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
ABI = 'x86_64-linux-android'
BUILTINS = 'lib/clang/19/lib/linux/libclang_rt.builtins-x86_64-android.a'
ARCHIVES = {
    'libm.a': '738000a19883f89e0e6767090625532e89d876487414eeb77f7d454d1dbe5d65',
    'libc.a': 'be982fead4075f4bfc5c545696e551d8c19a838a6ed5697f350169362be302aa',
    Path(BUILTINS).name: '82419d3e4735288342b2042c7418c3f49e352a721f43ce3966918a835580326a',
}
COMPILER = ROOT / 'build/ziran-compile'
RUNNER = ROOT / 'build/ziran-run'


COMPLEX = ('cacos casin catan ccos csin ctan cacosh casinh catanh ccosh csinh ctanh '
           'cexp clog csqrt conj cproj cpow').split()
MULTI = {name + suffix for name in COMPLEX + ['frexp', 'modf', 'remquo']
         for suffix in ('', 'f', 'l')}


def cases():
    # Dyadic inputs are represented exactly at all three precisions. Compare
    # long double results after conversion to double (ZX uses binary64).
    for names, arguments in [
        ('acos asin atan cos sin tan asinh atanh cosh sinh tanh exp exp2 expm1 '
         'log1p cbrt fabs erf erfc', ('-0.75', '0.5', '0.125')),
        (' '.join(COMPLEX[:-1] + ['cabs', 'carg', 'creal', 'cimag']),
         ('0.5 + 0.25 * I', '-0.75 + 1.25 * I', '2.0 - 0.5 * I')),
        ('cpow', ('0.5 + 0.25 * I, 2.0', '-0.75 + 1.25 * I, 0.5 + I', '2.0 - 0.5 * I, -1.0')),
        ('frexp modf', ('-3.25', '0.125', '8.5')),
        ('remquo', ('5.5, 2.0', '-3.5, 1.0', '0.75, -0.5')),
        ('acosh', ('1.0', '1.25', '3.5')),
        ('sqrt log log10 log2 logb ilogb lgamma tgamma', ('0.5', '1.25', '8.0')),
        ('ceil floor nearbyint rint round trunc lrint llrint lround llround',
         ('-2.5', '2.5', '-3.75')),
        ('atan2 hypot fmod remainder copysign fdim fmax fmin',
         ('-3.25, 2.0', '1.5, -2.25', '5.5, 1.25')),
        ('pow', ('2.0, -3.0', '0.25, 0.5', '-3.0, 3.0')),
        ('ldexp scalbn scalbln', ('-1.25, 3', '0.75, -4', '2.0, 0')),
        ('fma', ('1.5, -2.0, 0.25', '3.25, 2.0, -6.0', '-0.5, -0.5, 1.0')),
    ]:
        for name in names.split():
            for suffix in ('', 'f', 'l'):
                yield name + suffix, arguments, 2e-6 if suffix == 'f' else 2e-13


def program():
    lines = ['#include <math.h>', '#include <complex.h>', '#include <stdio.h>',
             'static void emit(double x) {',
             '  union { double value; unsigned words[2]; } u;',
             '  u.value = x;',
             '  printf(" %u %u", u.words[0], u.words[1]);',
             '}', 'static void emit_complex(double complex z) {',
             '  emit(creal(z));', '  emit(cimag(z));',
             '}', 'int main(void) {']
    for name, args, _ in cases():
        lines.append(f'  printf("{name}");')
        for arg in args:
            if name.startswith(('frexp', 'modf', 'remquo')):
                kind = {'modf': 'double', 'modff': 'float', 'modfl': 'long double'}.get(name, 'int')
                lines.append(f'  {{ {kind} out = 0; emit({name}({arg}, &out)); emit(out); }}')
            elif name in MULTI:
                lines.append(f'  emit_complex({name}({arg}));')
            else:
                lines.append(f'  emit((double){name}({arg}));')
        lines.append('  printf("\\n");')
    return '\n'.join([*lines, '  return 0;', '}', ''])


def command(*args):
    return subprocess.check_output(args, cwd=ROOT, text=True, timeout=120)


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def reference(tools, archive, source, directory):
    # The .so files in the sysroot are link stubs. Resolve every tested call
    # from libm.a before adding Linux process startup and stdout support.
    obj = directory / 'calls.o'
    resolved = directory / 'resolved.o'
    executable = directory / 'reference'
    command(tools / 'bin/clang', '--target=' + ABI + '35', '-std=c99', '-O2',
            '-fno-builtin', '-c', source, '-o', obj)
    # Bionic exports double ldexp from libc. Pull only its implementation,
    # leaving stdout to the host and avoiding any Android process startup.
    ldexp = directory / 's_scalbn.o'
    ldexp.write_bytes(subprocess.check_output([tools / 'bin/llvm-ar', 'p',
                                              archive.with_name('libc.a'), ldexp.name]))
    command(tools / 'bin/ld.lld', '-r', obj, ldexp, archive,
            tools / BUILTINS, '-o', resolved)

    def symbols(file, flag):
        return set(command(tools / 'bin/llvm-nm', '--format=just-symbols', flag, file).splitlines())

    expected = {name for name, _, _ in cases()}
    calls = symbols(obj, '--undefined-only')
    definitions = symbols(resolved, '--defined-only')
    if expected - (calls & definitions):
        raise ValueError(f'Missing NDK calls: {sorted(expected - (calls & definitions))}')
    unresolved = symbols(resolved, '--undefined-only') - {'printf', '__stack_chk_fail'}
    if unresolved:
        raise ValueError(f'Unexpected host dependencies: {sorted(unresolved)}')
    command('cc', resolved, '-o', executable)
    return executable


def parse(output):
    rows = output.splitlines()
    if len(rows) != len(list(cases())):
        raise ValueError('Incomplete NDK math output')
    result = {}
    for row, (name, args, _) in zip(rows, cases()):
        key, *values = row.split()
        count = len(args) * (2 if name in MULTI else 1)
        if key != name or len(values) != 2 * count or key in result:
            raise ValueError(f'Unexpected NDK math row: {row}')
        result[key] = list(struct.unpack(f'<{count}d', struct.pack(f'<{2*count}I', *map(int, values))))
    return result


def compare(inventory, outputs):
    checks = {}
    for name, args, tolerance in cases():
        expected = outputs['reference'][name]
        count = len(args) * (2 if name in MULTI else 1)
        if len(expected) != count or not all(map(math.isfinite, expected)):
            raise ValueError(f'Invalid NDK reference for {name}')
        results = {}
        for target in ('zx', 'native'):
            actual = outputs[target][name]
            passed = all(math.isclose(a, b, rel_tol=tolerance) and
                         math.copysign(1, a) == math.copysign(1, b)
                         for a, b in zip(actual, expected, strict=True))
            results[target] = dict(passed=passed, values=[v if math.isfinite(v) else str(v) for v in actual])
        status = 'pass' if all(row['passed'] for row in results.values()) else 'fail'
        checks[name] = dict(arguments=args, reference=expected, relative_tolerance=tolerance,
                            executors=results, status=status)
    rows = []
    for entry in inventory['symbols']:
        group, symbol = entry.split(':', 1)
        name = symbol.split('@@', 1)[0]
        lib = 'libc.so' if name == 'ldexp' else 'libm.so'
        check = checks.pop(name, None) if group == f'{ABI}/{lib}' else None
        rows.append(dict(id=entry, **(check or {'status': 'untested'})))
    if checks or len(rows) != inventory['total']:
        raise ValueError(f'NDK cases disagree with pinned inventory: {sorted(checks)}')
    return rows


def measure(inventory, samples=0):
    if platform.system() != 'Linux' or platform.machine() != 'x86_64':
        raise RuntimeError('NDK math requires a Linux x86-64 host')
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    release = inventory['version'].split()[0]
    tools = sdk / 'ndk' / release / 'toolchains/llvm/prebuilt/linux-x86_64'
    archive = tools / 'sysroot/usr/lib' / ABI / 'libm.a'
    command('make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run')
    inputs = [archive, archive.with_name('libc.a'), tools / BUILTINS, COMPILER, RUNNER,
              Path(__file__), HERE / 'native.py', ROOT / 'src/compiler/frontends/c99/include/math.h',
              ROOT / 'src/compiler/frontends/c99/include/complex.h']
    before = {p.name: digest(p) for p in inputs}
    if any(before[name] != digest for name, digest in ARCHIVES.items()):
        raise ValueError('NDK math archive differs from the pinned implementation')
    with tempfile.TemporaryDirectory(prefix='ndk-math-') as scratch:
        directory = Path(scratch)
        source, image, binary = (directory / f'calls{ext}' for ext in ('.c', '.zx', ''))
        source.write_text(program())
        oracle = reference(tools, archive, source, directory)
        command(COMPILER, 'source', source, '-o', image)
        command(COMPILER, 'build', image, '--target', 'native', '-o', binary)
        commands = {'reference': [oracle], 'zx': [RUNNER, image], 'native': [binary]}
        outputs = {key: parse(command(*args)) for key, args in commands.items()}
        rows = compare(inventory, outputs)
        timings = {key: [] for key in commands}
        order = list(commands)
        for _ in range(samples):
            for key in order:
                start = perf_counter_ns()
                output = command(*commands[key])
                elapsed = perf_counter_ns() - start
                if parse(output) != outputs[key]:
                    raise ValueError(f'Non-repeatable output from {key}')
                timings[key].append(elapsed)
            order = order[1:] + order[:1]
        if before != {p.name: digest(p) for p in inputs}:
            raise ValueError('NDK inputs changed during measurement')
        artifacts = {p.name: digest(p) for p in (source, oracle, image, binary)}
    passed = sum(row['status'] == 'pass' for row in rows)
    failed = sum(row['status'] == 'fail' for row in rows)
    report = {key: value for key, value in inventory.items() if key != 'symbols'}
    report.update(verified=passed, failed=failed, untested=len(rows) - passed - failed,
                  missing=len(rows) - passed, results=rows, inputs=before, artifacts=artifacts,
                  scope='Linux host, x86_64 NDK static libm and libc finite results converted to double. '
                        'No Android device, dynamic linking or other ABIs measured.')
    if samples and not failed:
        report['benchmark'] = dict(samples_ns=timings, median_ns={k: median(v) for k, v in timings.items()})
    return report
