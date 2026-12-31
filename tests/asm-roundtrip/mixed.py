#!/usr/bin/env python3
"""Run from the SDK root with python3 -B tests/asm-roundtrip/mixed.py."""

import json
from pathlib import Path
import re
import struct
import tempfile

from verify import CLANG, EXPORTS, HERE, TARGETS, ZIRAN, run, runtime_objects, verify_exports


def single(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def expected(x):
    if x == 254:
        return struct.pack('<fd', -0.0, -0.0)
    y = x + 0.125
    base = single((x + 1) / 7)
    # Collect the integer terms independently. Round the float arguments
    # before promotion, preserving the rounding at the nested return as well.
    products = [(y + i) * single(base + delta) * sign
                for i, (delta, sign) in enumerate(((1, 1), (-2, -1), (3, 1),
                                                    (-4, 1), (5, -1)))]
    # Evaluate the nested returns from the deepest call outwards.
    levels = [x]
    while levels[-1]:
        levels.append(levels[-1] // 16)
    inner = outer = 0.0
    for level in reversed(levels):
        term = single((y + 5 + base) / (level + 3))
        inner = single(term + inner / 2)
        outer = sum(products) + x * x + 31 * x - 35 + inner + outer / 4
    return struct.pack('<fd', inner, outer)


def check_calls(listing, functions):
    # Require the generated main to call the wide body and that body to call
    # the float helper. Unreferenced standalone definitions are insufficient.
    caller = None
    edges = set()
    for line in listing.read_text().splitlines():
        label = re.match(r'^(\w+):', line)
        if label:
            caller = None
            body = re.fullmatch(r'(?:fn_zxu|zx_tu)_\w+_(\d+)', label[1])
            if body:
                caller = functions[int(body[1])]['name']
        call = re.match(r'\s*(?:bl|callq?)\s+zx_tu_\w+_(\d+)\b', line)
        if caller and call:
            callee = functions[int(call[1])]
            edges.add((caller, callee['name'], len(callee['parameters'])))
    required = {('__c_main', 'combine', 21), ('combine', 'narrow', 3)}
    if required - edges:
        raise RuntimeError(f'{listing.name}: missing native calls {required - edges}')


def main(work):
    cases = {bytes([x, offset]): byte for x in (0, 17, 129, 253, 254)
             for offset, byte in enumerate(expected(x))}
    # NaN payload propagation is platform dependent. Both returns must be NaN.
    cases[bytes([255, 0])] = 78
    src = work / 'mixed.c'
    src.write_bytes((HERE / src.name).read_bytes())
    reference = work / 'reference'
    run(CLANG, '-std=c99', '-O2', '-ffp-contract=off', src, '-o', reference)
    for data, code in cases.items():
        run(reference, data=data, expected=code)
    reference.unlink()
    image = work / 'mixed.zx'
    run(ZIRAN, 'build', src, '-o', image)
    src.unlink()
    for data, code in cases.items():
        run(ZIRAN, 'run', image, data=data, expected=code)
    runtimes = {arch: runtime_objects(arch, work) for arch in TARGETS}
    verify_exports(image, src.name, cases, runtimes)
    functions = json.loads(run(ZIRAN, 'inspect', image, '--details').stdout)['functionTable']
    for target in EXPORTS:
        check_calls(work / (target + '.s'), functions)
    print(f'{len(cases)} inputs passed Clang, saved ZX and {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        main(Path(folder))
