#!/usr/bin/env python3
"""Compare raw Clang 19 assembly with saved ZX on x86-64 Linux.

Run python3 -B tests/asm-roundtrip/exposure.py from the built SDK root.
Requires llvm-mc-19, clang-19, ld.lld-19, qemu-arm, qemu-aarch64 and zx01-check.
Use --exports to execute native exports on all four targets too.
Use --matrix to include unoptimized and size-optimized sources.
Every generated case must match the reference. --smoke runs just the raw
x86 linear program and requires it to return 5, 82,
140 and 254 for inputs 0, 11, 129 and 255 respectively.

A form is a distinct LLVM MC opcode in the generated sources for one ISA.
The numerator counts forms present in programs matching on all inputs. This
measures exposure only. Branches may leave some instructions unexecuted.
Handwritten controls and reference entry points are outside both counts.
"""

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from verify import (CASES as FIXTURES, EXPORTS, HERE, TARGETS, assemble, execute, run,
                    runtime_objects, verify_exports)

ROOT = HERE.parents[1]
MODES = {
    'x86_64': ('x86_64', '.s', []),
    'armv7': ('arm32', '.arm.s', ['-marm']),
    'thumb2': ('arm32', '.arm.s', ['-mthumb']),
    'aarch64': ('aarch64', '.aarch64.s', []),
}
INPUTS = (0, 11, 129, 255)
# Each result is independently checked before it becomes a ZX reference.
CASES = {
    'linear': ('return x*7+5;', lambda x: x * 7 + 5),
    'select': ('return x<90 ? x+13 : 255-x;', lambda x: x + 13 if x < 90 else 255 - x),
    'rotate': ('return __builtin_rotateleft32(x*0x1020304u, 9);',
               lambda x: (x * 0x1020304 >> 23)),
    'quotient': ('return (x*103u+17)/7;', lambda x: (x * 103 + 17) // 7),
    'locals': ('volatile unsigned a[2]={x, 37}; return a[0]^a[1];', lambda x: x ^ 37),
    'loop': ('unsigned s=1; while (x) {s=s*3+x; --x;} return s;',
             lambda x: sum(i * 3**(i-1) for i in range(1, x+1)) + 3**x),
    'float': ('volatile float f=x; return (unsigned)(f*0.5f+9.0f);', lambda x: x // 2 + 9),
    # These operations force Clang to move values across register pairs on
    # ARM32. Fold high bits into the independently checked process status.
    'cross_word': ('volatile unsigned long long n=x; '
                   'n=n*0x1122334455667789ull+0xfedcba9876543210ull; return (n>>31)^n;',
                   lambda x: fold_product(x * 0x1122334455667789 + 0xfedcba9876543210)),
    'variable_shift': ('unsigned long long n=0xe675120ad0218431ull; return n>>(x&63);',
                       lambda x: 0xe675120ad0218431 >> (x & 63)),
    'halfword': ('volatile unsigned short h=x*499u+31; return (h>>8)^h;',
                 lambda x: ((x * 499 + 31) >> 8) ^ (x * 499 + 31)),
    'double': ('volatile double f=x; return (int)(f*0.25-13.5);',
               lambda x: int(x / 4 - 13.5)),
    'count': ('return __builtin_popcount(x*0x10101u);', lambda x: x.bit_count() * 3),
    'reverse': ('return __builtin_bitreverse32(x)>>24;', lambda x: int(f'{x:08b}'[::-1], 2)),
    'borrow': ('volatile unsigned long long n=0x0400000051ull-x; return (n>>32)+(n&255);',
               lambda x: ((0x0400000051 - x) >> 32) + ((0x0400000051 - x) & 255)),
    'signed_half': ('volatile signed char a=x; return ((int)a*103-13)>>6;',
                    lambda x: ((x if x < 128 else x - 256) * 103 - 13) >> 6),
}


def fold_product(n):
    return (n >> 31) ^ n


def sdk(*command, data=b''):
    return subprocess.run(command, cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                          input=data, capture_output=True, timeout=30)


# Guard against accidentally shrinking the generated instruction set.
MIN_FORMS = {
    'x86_64': {'O0': 66, 'Os': 62, 'O2': 61},
    'armv7': {'O0': 57, 'Os': 59, 'O2': 59},
    'thumb2': {'O0': 67, 'Os': 68, 'O2': 68},
    'aarch64': {'O0': 61, 'Os': 64, 'O2': 63},
}


def inventory(src, triple):
    listing = run('llvm-mc-19', '-triple=' + triple, '-show-inst', src).stdout.decode()
    # Use the LLVM opcode name, not the numeric ID, which shifts between releases.
    instructions = re.findall(r'^[ \t]*(\S+)[^\n]*?<MCInst #\d+ (\w+)', listing, re.M)
    if not instructions or len(instructions) != listing.count('<MCInst #'):
        raise RuntimeError(f'{src.name}: incomplete LLVM instruction inventory')
    return instructions


def classify(built, src, image, instructions):
    message = built.stderr.decode(errors='replace').strip().replace(str(src.parent) + '/', '')
    if (built.returncode < 0 or image.exists() or src.name not in message
            or not re.search(r'line \d+', message)):
        raise RuntimeError(f'{src.name}: unexpected SDK failure {built.returncode}: {message[:500]}')
    rejected = re.search(r'line (\d+): invalid or unsupported statement (\w+)', message)
    if rejected:
        line, mnemonic = rejected.groups()
        original = src.read_text().splitlines()[int(line)-1].strip()
        forms = {form for op, form in instructions if op == mnemonic}
        if original.split()[0] == mnemonic and len(forms) == 1:
            return 'instruction ' + mnemonic, f'{message} [{forms.pop()}] {original}'
    return 'unclassified build failure', message[:500]


def compare(src, instructions, expected, work):
    image = work / 'saved.zx'
    built = sdk(ROOT / 'build/ziran-compile', 'build', src, '--target', 'zx', '-o', image)
    if built.returncode:
        return classify(built, src, image, instructions)
    if src.parent == work:
        src.unlink()
    run(ROOT / 'spec/zx-spec/build/zx01-check', image)
    for data, status in expected.items():
        actual = sdk(ROOT / 'build/ziran-run', image, data=data)
        if (actual.returncode, actual.stdout, actual.stderr) == (status, b'', b''):
            continue
        detail = (f'input {data.hex()} expected {status}, got {actual.returncode} '
                  f'{actual.stdout[:80]!r} {actual.stderr[:130]!r}')
        return 'wrong result', detail
    return 'matched', ''


def measure(work, mode, name, body, oracle, runtimes, level):
    arch, suffix, flags = MODES[mode]
    triple = TARGETS[arch][0]
    src = work / (name + suffix)
    c = work / 'case.c'
    c.write_text('extern int getchar(void);\nint main(void) { unsigned x=getchar(); '
                 + body + ' }\n')
    # The freestanding reference has no ARM EABI library. Select the ARMv7
    # integer divide extension for -O0 instead of emitting __aeabi_uidiv.
    if arch == 'arm32' and level == 'O0':
        flags = [*flags, '-mcpu=cortex-a15']
    run('clang-19', '--target=' + triple, *flags, '-ffreestanding', '-' + level,
        '-fno-unroll-loops', '-S', c, '-o', src)
    c.unlink()
    instructions = inventory(src, triple)
    forms = {form for _, form in instructions}
    if mode in ('armv7', 'thumb2') and (mode == 'thumb2') != any(f.startswith('t') for f in forms):
        raise RuntimeError(f'{mode}/{name}: wrong ARM mode {sorted(forms)}')
    obj = work / 'case.o'
    assemble(arch, src, obj)
    expected = execute(arch, obj, {bytes([x]): oracle(x) & 255 for x in INPUTS})
    result = compare(src, instructions, expected, work)
    if runtimes and result[0] == 'matched':
        try:
            verify_exports(work / 'saved.zx', f'{mode}/{name}', expected, runtimes)
        except RuntimeError as error:
            return forms, ('export failed', str(error))
    return forms, result


def controls():
    # Keep executable x86 regression checks independent of Clang file directives.
    for name, arch, expected in FIXTURES:
        if arch != 'x86_64' or not name.endswith('.s'):
            continue
        with tempfile.TemporaryDirectory(prefix='asm-control-') as tmp:
            work = Path(tmp)
            src, obj = HERE / name, work / 'reference.o'
            assemble(arch, src, obj)
            if isinstance(expected, int):
                expected = {b'': expected}
            reference = execute(arch, obj, expected)
            instructions = inventory(src, TARGETS[arch][0])
            status, detail = compare(src, instructions, reference, work)
            if status != 'matched':
                raise RuntimeError(f'{name}: {status}: {detail}')
            print(f'x86_64 control {name}: {len(reference)} inputs matched')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--require-complete', action='store_true', help=argparse.SUPPRESS)
    parser.add_argument('--forms', action='store_true', help='list all exposed LLVM opcode names')
    parser.add_argument('--smoke', action='store_true', help='require the raw x86 linear case')
    parser.add_argument('--case', choices=CASES, action='append',
                        help='select a generated program (repeat for several)')
    parser.add_argument('--matrix', action='store_true',
                        help='compile each program at -O0, -Os and -O2')
    parser.add_argument('--exports', action='store_true',
                        help='execute each generated image as ARMv7, Thumb-2, AArch64 and x86-64')
    args = parser.parse_args()
    if args.case and args.smoke:
        parser.error('--case and --smoke select different programs')
    if args.matrix and args.smoke:
        parser.error('--smoke selects a single -O2 case')
    with tempfile.TemporaryDirectory(prefix='asm-runtime-') as tmp:
        runtimes = {arch: runtime_objects(arch, Path(tmp)) for arch in TARGETS} if args.exports else {}
        check(args, runtimes)


def check(args, runtimes):
    failures = []
    if not args.smoke and not args.case:
        controls()
    names = ['linear'] if args.smoke else args.case or CASES
    cases = {name: CASES[name] for name in names}
    levels = ('O0', 'Os', 'O2') if args.matrix else ('O2',)
    for mode in (['x86_64'] if args.smoke else MODES):
        for level in levels:
            exposed, matched = set(), set()
            passed = 0
            for name, (body, oracle) in cases.items():
                with tempfile.TemporaryDirectory(prefix='asm-exposure-') as tmp:
                    forms, (status, detail) = measure(Path(tmp), mode, name, body, oracle, runtimes, level)
                exposed.update(forms)
                if status == 'matched':
                    passed += 1
                    matched.update(forms)
                else:
                    print(f'{mode}/{level}/{name}: {status}: {detail}')
                    failures.append(f'{mode}/{level}/{name}')
            print(f'{mode} {level}: {passed}/{len(cases)} programs matched on all '
                  f'{len(INPUTS)} inputs, {len(matched)}/{len(exposed)} forms in matching programs')
            if runtimes:
                print(f'  {passed * len(INPUTS) * len(EXPORTS)} verified native executions '
                      f'across {", ".join(EXPORTS)}', flush=True)
            if args.forms:
                print('  exposed:', ' '.join(sorted(exposed)))
            if exposed - matched:
                print('  outside matching programs:', ' '.join(sorted(exposed - matched)))
            if not args.smoke and not args.case and len(exposed) < MIN_FORMS[mode][level]:
                failures.append(f'{mode} {level}: LLVM inventory shrank below {MIN_FORMS[mode][level]} forms')
    if failures:
        raise SystemExit('Failing cases: ' + ', '.join(failures))


if __name__ == '__main__':
    main()
