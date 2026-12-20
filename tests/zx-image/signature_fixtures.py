#!/usr/bin/env python3
"""Standalone callable declarations, function bindings and direct-link fixtures."""

import argparse
import os
from pathlib import Path
import subprocess
import struct
import tempfile
from ssa_fixtures import block, op, words

ROOT = Path(__file__).resolve().parents[2]
NONE = 0xffffffff


def image(revision=1, signatures=None, functions=None):
    if signatures is None:
        signatures = [([], 0, 0)]
    if functions is None:
        functions = [(0, 0, [block([], op(82))])]
    body = words(1, 1) + b'm\0\0\0' + words(0, len(signatures))
    for parameters, result, convention in signatures:
        body += words(len(parameters), *parameters, result, convention)
    if revision == 2:
        body += words(0)
    body += words(0, 1, 0, 0, 0, 0, 0, len(functions))
    for signature, captures, blocks in functions:
        body += words(0, 0, signature, captures, len(blocks), *(w for b in blocks for w in b))
    body += words(0, 0, NONE, NONE, 0)
    return b'ZX01' + words(revision, len(body) + 16, 0) + body


def fixtures():
    initial = (0, 0, [block([], op(82))])
    supported = (1, 4, 5, 6, 7, 8, 9, 11, 15, 16, 17)
    for revision in (1, 2):
        def case(name, valid, **arguments):
            return f'rev{revision}-{name}', valid, image(revision, **arguments)

        for value in (*range(19), NONE):
            yield case(f'parameter-{value}', value in supported,
                       signatures=[([], 0, 0), ([value], 0, 0)])
            yield case(f'result-{value}', value == 0 or value in supported,
                       signatures=[([], 0, 0), ([], value, 0)])
        for convention in (0, 1, 2, 3, 4, NONE):
            for parameters, result in (([], 0), ([], 8), ([8], 8), ([4], 8),
                                        ([8, 8], 8), ([8], 4)):
                valid = (convention == 0 or
                         convention in (1, 2) and parameters == [8] and result == 8 or
                         convention == 3 and result == 8)
                yield case(f'convention-{convention}-{parameters}-{result}', valid,
                           signatures=[([], 0, 0), (parameters, result, convention)])
        for entry, valid in (([4], True), ([], False), ([7], False), ([4, 4], False)):
            yield case(f'entry-{entry}', valid, signatures=[([], 0, 0), ([4], 4, 0)],
                       functions=[initial, (1, 0, [block(entry, op(82, 0, 0))])])
        for returned, valid in ((op(82, 0, 0), True), (op(82), False),
                                 (op(82, 0, 1), False), (op(82, 0, 0, 0), False)):
            yield case(f'return-{returned}', valid, signatures=[([], 0, 0), ([4], 4, 0)],
                       functions=[initial, (1, 0, [block([4], op(4, 8), returned)])])
        yield case('void-extra-return', False,
                   functions=[(0, 0, [block([], op(4, 8), op(82, 0, 0))])])
        for captures in (0, 1):
            yield case(f'initializer-captures-{captures}', captures == 0,
                       functions=[(0, captures, [block([], op(82))])])
        yield case('initializer-nonvoid', False, signatures=[([], 8, 0)],
                   functions=[(0, 0, [block([], op(4, 8), op(82, 0, 0))])])
        yield case('initializer-async', False, signatures=[([], 8, 3)],
                   functions=[(0, 0, [block([], op(4, 8), op(82, 0, 0))])])
        for edge_type in (4, 7):
            yield case(f'edge-type-{edge_type}', edge_type == 4,
                       signatures=[([], 0, 0), ([4], 0, 0)], functions=[initial,
                       (1, 0, [block([4], op(80, 0, 1, 1, 0)), block([edge_type], op(82))])])
        for target, valid in ((1, True), (2, True), (0, False), (3, False), (NONE, False)):
            yield case(f'direct-target-{target}', valid,
                       signatures=[([], 0, 0), ([4], 4, 0)], functions=[initial,
                       (1, 0, [block([4], op(37, 4, target, 0), op(82, 0, 1))]),
                       (1, 0, [block([4], op(82, 0, 0))])])
        for argument, result, arguments, valid in (
                (4, 4, [0], True), (7, 4, [0], False), (4, 7, [0], False),
                (4, 4, [], False), (4, 4, [0, 0], False)):
            yield case(f'direct-shape-{argument}-{result}-{arguments}', valid,
                       signatures=[([], 0, 0), ([argument], result, 0), ([4], 4, 0)],
                       functions=[initial,
                       (1, 0, [block([argument], op(37, result, 2, *arguments), op(82, 0, 1))]),
                       (2, 0, [block([4], op(82, 0, 0))])])
        yield case('direct-captured-target', False,
                   functions=[initial, (0, 0, [block([], op(37, 0, 2), op(82))]),
                              (0, 1, [block([], op(82))])])
        for convention in (1, 2, 3):
            parameters = [8] if convention != 3 else []
            body = ([op(54, 8, 0, 0)] if parameters else [op(4, 8)])
            returned = 1 if parameters else 0
            yield case(f'packed-function-{convention}', True,
                       signatures=[([], 0, 0), (parameters, 8, convention)],
                       functions=[initial, (1, 0, [block(parameters, *body, op(82, 0, returned))])])
            yield case(f'direct-convention-{convention}', False,
                       signatures=[([], 0, 0), (parameters, 8, convention)],
                       functions=[(0, 0, [block([], op(37, 8, 1), op(82))]),
                                  (1, 0, [block(parameters, *body, op(82, 0, returned))])])
        yield case('pack-escape', False, signatures=[([], 0, 0), ([8], 8, 1)],
                   functions=[initial, (1, 0, [block([8], op(82, 0, 0))])])
        yield case('projection-without-pack', False, signatures=[([], 0, 0), ([8], 8, 0)],
                   functions=[initial, (1, 0, [block([8], op(54, 8, 0, 0), op(82, 0, 1))])])
        for captures, values, valid in ((0, [], True), (1, [1], True),
                                        (1, [], False), (0, [1], False), (1, [0], False)):
            yield case(f'closure-{captures}-{values}', valid,
                       signatures=[([], 0, 0), ([], 11, 0)], functions=[initial,
                       (1, 0, [block([], op(4, 8), op(32, 12, 0),
                                     op(36, 11, 2, *values), op(82, 0, 2))]),
                       (0, captures, [block([], op(82))])])
        yield case('capture-initializer', False,
                   functions=[(0, 0, [block([], op(36, 11, 0), op(82))])])
        full = image(revision, signatures=[([], 0, 0), ([8], 8, 1)])
        for stop in range(48, 64):
            truncated = bytearray(full[:stop])
            struct.pack_into('<I', truncated, 8, len(truncated))
            yield f'rev{revision}-signature-truncated-{stop}', False, truncated
        overflow = bytearray(full)
        struct.pack_into('<I', overflow, 48, NONE)
        yield f'rev{revision}-signature-arity-overflow', False, overflow
        for code in (54, 55):
            for operands, result, valid in (([0, NONE], 8, True), ([1, 0], 8, False),
                                             ([0], 8, False), ([0, 0, 0], 8, False),
                                             ([0, 0], 1, False)):
                yield case(f'projection-{code}-{operands}-{result}', valid,
                           signatures=[([], 0, 0), ([8], 8, 1)], functions=[initial,
                           (1, 0, [block([8], op(code, result, *operands), op(82, 0, 1))])])


def check(executable, work, production=False):
    count = 0
    for name, valid, data in fixtures():
        saved = work / f'signature-{count}.zx'
        saved.write_bytes(data)
        readers = [[str(executable), str(saved)]]
        if production:
            readers.append([str(ROOT / 'build/ziran-compile'), 'inspect', str(saved), '--graph'])
        for reader in readers:
            result = subprocess.run(reader, cwd=ROOT, capture_output=True, text=True, timeout=30)
            assert result.returncode == (0 if valid else 1), (name, reader, result.stderr)
            assert 'Sanitizer' not in result.stderr, (name, result.stderr)
        count += 1
    return count


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--production', action='store_true')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='zx01-signatures-') as temporary:
        work = Path(temporary)
        reader = work / 'wire-framing'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c99', '-pedantic-errors',
                        '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                        '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                        '-fno-pie', '-no-pie', '-Isrc', 'tests/zx-image/wire-framing.c',
                        '-o', str(reader)], cwd=ROOT, check=True)
        count = check(reader, work, args.production)
    print(f'PASS {count} signature fixtures; ASan/UBSan')


if __name__ == '__main__':
    main()
