#!/usr/bin/env python3
"""Run from the SDK root with python3 -B tests/asm-roundtrip/indirect.py."""

import json
from pathlib import Path
import tempfile

from verify import CLANG, EXPORTS, HERE, TARGETS, ZIRAN, run, runtime_objects, verify_exports


MASK = (1 << 32) - 1
INITIAL = (0x13572468, 0x87654321, 0xABCDEF01, 0x31415926)


def evaluate(op, word, value):
    if op == 0:
        return (word + 5 * value) & MASK
    if op == 1:
        return 13 * (word ^ value) & MASK
    if op == 2:
        return (7 * word - value) & MASK
    high, low = divmod(word, 1 << 23)
    return (low * 512 + high) ^ value


def expected(x):
    a, b = x % 4, x // 4 % 4
    left = evaluate(a, INITIAL[a], x)
    first = left ^ (17 * x)
    # The fixture rewrites the second function pointer, even when a == b.
    right = evaluate((a + 1) % 4, (left + 37) & MASK if a == b else INITIAL[b], first)
    second = right ^ (17 * first)
    final = (right if a == b else left) + 37
    return (second + final + first) & MASK


def main(work):
    cases = {bytes([x, offset]): byte for x in (0, 5, 10, 15, 140, 129, 134, 251)
             for offset, byte in enumerate(expected(x).to_bytes(4, 'little'))}
    src = work / 'indirect.c'
    src.write_bytes((HERE / src.name).read_bytes())
    reference = work / 'reference'
    run(CLANG, '-std=c99', '-O2', src, '-o', reference)
    for data, code in cases.items():
        run(reference, data=data, expected=code)
    reference.unlink()
    image = work / 'indirect.zx'
    run(ZIRAN, 'build', src, '-o', image)
    src.unlink()
    for data, code in cases.items():
        run(ZIRAN, 'run', image, data=data, expected=code)
    info = json.loads(run(ZIRAN, 'inspect', image, '--details').stdout)
    slots = {'add': 0, 'mix': 1, 'sub': 2, 'rotate': 3}
    ids = [slots.get(f['name'], -1) for f in info['functionTable']]
    if not set(slots.values()).issubset(ids):
        raise RuntimeError('missing operation in saved image')
    runtimes = {}
    for arch in TARGETS:
        flags, objects = runtime_objects(arch, work)
        observer = work / (arch + '-observe.o')
        run(CLANG, *flags, '-DOP_IDS=' + ','.join(map(str, ids)), '-c',
            HERE / 'indirect.observe.c', '-o', observer)
        hooks = ['-Wl,--wrap=' + fn for fn in ('zx_native_bind', 'zx_ir_call', 'zx_dispose')]
        runtimes[arch] = (flags + hooks, objects + [observer])
    verify_exports(image, src.name, cases, runtimes)
    print(f'{len(cases)} inputs passed Clang, saved ZX and {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        main(Path(folder))
