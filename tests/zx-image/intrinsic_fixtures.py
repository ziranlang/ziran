#!/usr/bin/env python3
"""Current compatibility frame syntax and SSA roles; no compatibility execution."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile
from signature_fixtures import image
from ssa_fixtures import block, op

ROOT = Path(__file__).resolve().parents[2]
NONE = 0xffffffff


def body(revision, operation, operands, result=8, parameters=None):
    parameters = [8] * 8 if parameters is None else parameters
    return image(revision, signatures=[([], 0, 0), (parameters, 0, 0)],
                 functions=[(0, 0, [block([], op(82))]),
                            (1, 0, [block(parameters, op(41, result, operation, *operands), op(82))])])


def fixtures():
    # Concrete documented records; role positions deliberately independent of
    # the implementation table. No guest operation or callback is executed.
    samples = ((13, [0, 0, 1], 'ivv'), (14, [0, 0], 'iv'),
               (17, [0], 'v'), (20, [0, 1], 'vv'), (21, [0, 0], 'sv'),
               (22, [0, 1], 'vv'), (23, [0, 1, 2], 'vvv'), (24, [0], 'i'),
               (25, [0, 0, 1], 'vsv'), (44, [0], 'i'),
               (66, [0, 1, 2], 'vvv'), (67, [0], 'v'),
               (70, [0, 1], 'vv'), (71, [0, 1, 2], 'vvv'),
               (72, [0, 1, 2], 'vvv'), (73, [0, 0, 1, 2], 'vsvv'),
               (74, [12, 0, 1], 'ivv'))
    # Preserve the old width and both adjacent malformed cases for retired guards.
    retired = {14, 22}
    widths = {**{i: 6 for i in range(12)}, 12: 4, 13: 5, 14: 10,
              15: 6, 16: 6, 17: 4, 19: 5, 20: 4, 21: 4, 22: 4, 24: 6, 25: 7,
              **{i: 6 for i in range(30, 35)}}
    for revision in (1, 2):
        def case(name, valid, operation, operands, **arguments):
            return f'rev{revision}-{name}', valid, body(revision, operation, operands, **arguments)

        for operation, operands, roles in samples:
            result = 0 if operation == 23 else 8
            yield case(f'op-{operation}', True, operation, operands, result=result)
            for wrong in (0 if result else 8, 7):
                yield case(f'result-{operation}-{wrong}', False, operation, operands, result=wrong)
            for index, role in enumerate(roles):
                for invalid in ((8, NONE) if role == 'v' else
                                (1, NONE) if role == 's' else ()):
                    changed = operands[:]
                    changed[index] = invalid
                    yield case(f'role-{operation}-{index}-{invalid}', False,
                               operation, changed, result=result)
                if role == 'v':
                    parameters = [8] * 8
                    parameters[operands[index]] = 4
                    yield case(f'type-{operation}-{index}', False, operation, operands,
                               result=result, parameters=parameters)
            if operation in (13, 14, 22, 23, 24, 44, 66, 67, 70, 71, 72, 73, 74):
                yield case(f'short-{operation}', False, operation, operands[:-1], result=result)
                yield case(f'long-{operation}', False, operation, operands + [0], result=result)
        for operation in (0, 1, 19, 26, 64, 75, NONE):
            yield case(f'unknown-{operation}', False, operation, [])
        for selector in (*range(22), NONE):
            yield case(f'binary-{selector}', selector <= 20, 13, [selector, 0, 1])
        for selector in (*range(5), NONE):
            yield case(f'unary-{selector}', selector <= 3, 14, [selector, 0])
        for selector in (*range(38), NONE):
            width = widths.get(selector, 4)
            operands = [selector, *([0] * (width - 2))]
            yield case(f'guard-{selector}', selector in widths and selector not in retired, 74, operands)
            if selector in widths:
                yield case(f'guard-short-{selector}', False, 74, operands[:-1])
                yield case(f'guard-long-{selector}', False, 74, operands + [0])
        for selector in (23, 24):
            yield case(f'reserved-builtin-{selector}', False, 24, [selector])
        # Exact current table has 227 slots; test the newly extracted suffix
        # and its upper boundary, without embedding builtin behavior here.
        for selector in (0, 22, 25, 197, 198, 225, 226, 227, 228, NONE):
            yield case(f'builtin-bound-{selector}', selector < 227,
                       24, [selector])
        yield case('empty-array', True, 20, [])
        yield case('empty-object', True, 21, [])
        yield case('callee-only', True, 17, [0])
        yield case('missing-callee', False, 17, [])
        yield case('object-two-fields', True, 21, [0, 0, 0, 1])
        yield case('object-odd-fields', False, 21, [0, 0, 0])
        yield case('method-no-arguments', True, 25, [0, 0])
        yield case('method-no-name', False, 25, [0])
        yield case('ordinal-is-immediate', True, 44, [NONE])
        yield case('spread-array-two-pairs', True, 70, [0, 1, 2, 3])
        yield case('spread-object-two-triples', True, 71, [0, 1, 2, 3, 4, 5])
        yield case('call-spread-two-pairs', True, 72, [0, 1, 2, 3, 4])
        yield case('method-spread-two-pairs', True, 73, [0, 0, 1, 2, 3, 4])
        yield f'rev{revision}-missing-operation', False, image(revision, functions=[
            (0, 0, [block([], op(41, 8), op(82))])])
        for valid in (True, False):
            # The branch-local value cannot dominate the merge. An entry
            # value is available through both paths.
            value = 1 if valid else 2
            yield f'rev{revision}-intrinsic-dominance-{valid}', valid, image(revision,
                signatures=[([], 0, 0), ([1, 8], 0, 0)], functions=[
                (0, 0, [block([], op(82))]),
                (1, 0, [block([1, 8], op(81, 0, 0, 1, 0, 2, 0)),
                        block([], op(4, 8), op(80, 0, 3, 0)),
                        block([], op(80, 0, 3, 0)),
                        block([], op(41, 8, 14, 0, value), op(82))])])
        for operation, operands, unboxed, valid in (
                (20, [], 15, True), (21, [], 16, True),
                (14, [0, 0], 1, True), (14, [2, 0], 7, True),
                (20, [], 16, False), (21, [], 15, False),
                (14, [1, 0], 15, False), (14, [0, 0], 4, False)):
            yield f'rev{revision}-result-proof-{operation}-{unboxed}', valid, image(revision,
                signatures=[([], 0, 0), ([8], 0, 0)], functions=[
                (0, 0, [block([], op(82))]),
                (1, 0, [block([8], op(41, 8, operation, *operands),
                              op(7, unboxed, 1), op(82))])])
        for unboxed, valid in ((1, True), (7, True), (4, False), (15, False), (16, False)):
            yield f'rev{revision}-unproven-unbox-{unboxed}', valid, image(revision,
                signatures=[([], 0, 0), ([8], 0, 0)], functions=[
                (0, 0, [block([], op(82))]),
                (1, 0, [block([8], op(7, unboxed, 0), op(82))])])


def check(executable, work, production=False):
    count = 0
    for name, valid, data in fixtures():
        saved = work / f'intrinsic-{count}.zx'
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
    with tempfile.TemporaryDirectory(prefix='zx01-intrinsics-') as temporary:
        work = Path(temporary)
        reader = work / 'wire-framing'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c99', '-pedantic-errors',
                        '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                        '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                        '-fno-pie', '-no-pie', '-Isrc', 'tests/zx-image/wire-framing.c',
                        '-o', str(reader)], cwd=ROOT, check=True)
        count = check(reader, work, args.production)
    print(f'PASS {count} intrinsic fixtures; ASan/UBSan')


if __name__ == '__main__':
    main()
