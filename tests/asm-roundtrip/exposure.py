#!/usr/bin/env python3
"""Compare raw Clang 19 assembly with saved ZX on x86-64 Linux.

Run python3 -B tests/asm-roundtrip/exposure.py from the built SDK root.
Requires llvm-mc-19, clang-19, ld.lld-19, qemu-arm, qemu-aarch64 and zx01-check.
The default checks known diagnostics and fails on new gaps. --require-complete
fails on every gap. --smoke requires the x86 linear program to return 5, 82,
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

from verify import CASES as FIXTURES, HERE, TARGETS, assemble, execute, run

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
    'count': ('return __builtin_popcount(x*0x10101u);', lambda x: x.bit_count() * 3),
    'reverse': ('return __builtin_bitreverse32(x)>>24;', lambda x: int(f'{x:08b}'[::-1], 2)),
}


def sdk(*command, data=b''):
    return subprocess.run(command, cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                          input=data, capture_output=True, timeout=30)


# Baseline only specific observed failures. A successful replacement must pass
# the same four inputs. Never count a diagnostic as an executed form.
MIN_FORMS = {'x86_64': 39, 'armv7': 35, 'thumb2': 43, 'aarch64': 41}
KNOWN = {
    ('x86_64', 'float'): 'instruction mulss',
    ('x86_64', 'loop'): 'runtime termination 81',
    ('aarch64', 'count'): 'instruction uaddlv',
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
    if 'unsupported directive in ZX assembly: .file ' in message:
        return 'directive .file', message
    if 'invalid statement: .section .rodata.cst4,' in message:
        return 'directive .section .rodata.cst4', message
    if 'expected equal-width vector registers: mulss .LCPI0_0(%rip), %xmm0' in message:
        forms = {form for op, form in instructions if op == 'mulss'}
        if forms == {'MULSSrm_Int'}:
            return 'instruction mulss', f'{message} [MULSSrm_Int]'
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
    termination = []
    for data, status in expected.items():
        actual = sdk(ROOT / 'build/ziran-run', image, data=data)
        if (actual.returncode, actual.stdout, actual.stderr) == (status, b'', b''):
            continue
        detail = (f'input {data.hex()} expected {status}, got {actual.returncode} '
                  f'{actual.stdout[:80]!r} {actual.stderr[:130]!r}')
        if (actual.returncode == 1 and not actual.stdout
                and b'C termination requires an exit status and mode' in actual.stderr):
            termination.append((data.hex(), detail))
            continue
        return 'wrong result', detail
    if termination:
        inputs = ','.join(key for key, _ in termination)
        return 'runtime termination ' + inputs, ' / '.join(msg for _, msg in termination)
    return 'matched', ''


def measure(work, mode, name, body, oracle):
    arch, suffix, flags = MODES[mode]
    triple = TARGETS[arch][0]
    src = work / (name + suffix)
    c = work / 'case.c'
    c.write_text('extern int getchar(void);\nint main(void) { unsigned x=getchar(); '
                 + body + ' }\n')
    run('clang-19', '--target=' + triple, *flags, '-ffreestanding', '-O2',
        '-fno-unroll-loops', '-S', c, '-o', src)
    c.unlink()
    instructions = inventory(src, triple)
    forms = {form for _, form in instructions}
    if mode in ('armv7', 'thumb2') and (mode == 'thumb2') != any(f.startswith('t') for f in forms):
        raise RuntimeError(f'{mode}/{name}: wrong ARM mode {sorted(forms)}')
    obj = work / 'case.o'
    assemble(arch, src, obj)
    expected = execute(arch, obj, {bytes([x]): oracle(x) & 255 for x in INPUTS})
    return forms, compare(src, instructions, expected, work)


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
    parser.add_argument('--require-complete', action='store_true', help='fail on known gaps too')
    parser.add_argument('--forms', action='store_true', help='list all exposed LLVM opcode names')
    parser.add_argument('--smoke', action='store_true', help='require the raw x86 linear case')
    args = parser.parse_args()
    failures = []
    if not args.smoke:
        controls()
    cases = {'linear': CASES['linear']} if args.smoke else CASES
    for mode in (['x86_64'] if args.smoke else MODES):
        exposed, matched = set(), set()
        passed = 0
        for name, (body, oracle) in cases.items():
            with tempfile.TemporaryDirectory(prefix='asm-exposure-') as tmp:
                forms, (status, detail) = measure(Path(tmp), mode, name, body, oracle)
            exposed.update(forms)
            if status == 'matched':
                passed += 1
                matched.update(forms)
            else:
                print(f'{mode}/{name}: {status}: {detail}')
                if args.smoke or args.require_complete or KNOWN.get((mode, name)) != status:
                    failures.append(f'{mode}/{name}')
        print(f'{mode}: {passed}/{len(cases)} programs matched on all '
              f'{len(INPUTS)} inputs, {len(matched)}/{len(exposed)} forms in matching programs')
        if args.forms:
            print('  exposed:', ' '.join(sorted(exposed)))
        if exposed - matched:
            print('  outside matching programs:', ' '.join(sorted(exposed - matched)))
        if not args.smoke and len(exposed) < MIN_FORMS[mode]:
            failures.append(f'{mode}: LLVM inventory shrank below {MIN_FORMS[mode]} forms')
    if failures:
        raise SystemExit('Failing cases: ' + ', '.join(failures))


if __name__ == '__main__':
    main()
