#!/usr/bin/env python3
"""Run from the SDK root with python3 -B tests/asm-roundtrip/reverse.py."""

import json
import re
from pathlib import Path
import tempfile

from verify import CLANG, EXPORTS, HERE, TARGETS, ZIRAN, run, runtime_objects, verify_exports


def expected(x):
    raw = bytes.fromhex('13579bdf2468ace081234567deadbeef31415926abcdef0176543210fedcba98')
    table = [int.from_bytes(raw[i:i + 4], 'big') for i in range(0, len(raw), 4)]
    weights = (1, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37)
    result = 0
    for index, operand in ((x % 8, x), (x // 8 % 8, x + 1)):
        old = table[index]
        args = table + [operand, old, operand ** 2, old ^ operand]
        terms = [v * w for v, w in zip(args, weights)]
        table[index] = (sum(terms[:6]) ^ sum(terms[6:])) % (1 << 32)
        result ^= old + table[index]
    return (result ^ table[x % 8]) % (1 << 32)


def main(work):
    # Include both aliasing writes and writes to distinct table slots.
    cases = {bytes([x, offset]): byte for x in (0, 1, 9, 23, 127, 128, 254, 255)
             for offset, byte in enumerate(expected(x).to_bytes(4, 'little'))}
    src = work / 'reverse.c'
    src.write_bytes((HERE / src.name).read_bytes())
    reference = work / 'reference'
    run(CLANG, '-std=c99', '-O2', src, '-o', reference)
    for data, code in cases.items():
        run(reference, data=data, expected=code)
    reference.unlink()

    image = work / 'reverse.zx'
    run(ZIRAN, 'build', src, '-o', image)
    src.unlink()
    info = json.loads(run(ZIRAN, 'inspect', image, '--details').stdout)
    signatures = {(f['name'], len(f['parameters'])) for f in info['functionTable']}
    if not {('fold', 12), ('update', 2), ('__c_init', 0)} <= signatures:
        raise RuntimeError('missing wide call, nested update or data initializer')
    for data, code in cases.items():
        run(ZIRAN, 'run', image, data=data, expected=code)
    runtimes = {arch: runtime_objects(arch, work) for arch in TARGETS}
    verify_exports(image, src.name, cases, runtimes)
    # Inlining every wide call would leave the result intact while losing
    # coverage of argument passing across a native call boundary.
    folds = {i for i, fn in enumerate(info['functionTable']) if fn['name'] == 'fold'
             and len(fn['parameters']) == 12}
    for target in EXPORTS:
        listing = (work / (target + '.s')).read_text()
        calls = re.findall(r'^\s*(?:bl|callq?)\s+zx_tu_\w+_(\d+)\b', listing, re.M)
        if not folds.intersection(map(int, calls)):
            raise RuntimeError(f'{target}: no native call to the 12-argument fold')
    print(f'{len(cases)} inputs passed Clang, saved ZX and {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        main(Path(folder))
