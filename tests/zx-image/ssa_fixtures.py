#!/usr/bin/env python3
"""Independent SSA/dominance fixtures; add --production in a compiler slot."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
NONE = 0xffffffff


def words(*values):
    return struct.pack('<' + 'I' * len(values), *values)


def op(code, result=0, *args):
    return [code | result << 8 | len(args) << 16, *args]


def block(parameters, *instructions):
    return [len(parameters), *parameters, len(instructions),
            *(word for instruction in instructions for word in instruction)]


def image(blocks, parameters=(), result=4):
    body = words(1, 1) + b'm\0\0\0' + words(0, 2, 0, 0, 0)
    body += words(len(parameters), *parameters, result, 0)
    body += words(0, 1, 0, 0, 0, 0, 0)  # imports, module table
    body += words(2, 0, 0, 0, 0, 1, *block([], op(82)))
    body += words(0, 0, 1, 0, len(blocks), *(w for b in blocks for w in b))
    body += words(0, 0, NONE, NONE, 0)
    return b'ZX01' + words(1, len(body) + 16, 0) + body


def fixtures():
    for value, valid in ((0, True), (1, False), (NONE, False)):
        yield f'same-block-{value}', valid, image([
            block([4], op(12, 4, value, 0), op(82, 0, 1))], [4])
    # Block 2 dominates block 1 despite being serialized after the use.
    later = [block([], op(80, 0, 2, 0)),
             block([], op(12, 4, 1, 1), op(82, 0, 0)),
             block([], op(1, 4, 7), op(80, 0, 1, 0))]
    yield 'later-dominating-block', True, image(later)
    yield 'later-scope-exit', True, image(later[:2] + [
        block([], op(1, 4, 7), op(87, 0, 1, 0))])
    # Entry bool id 0; definitions on each branch are ids 1 and 2.
    diamond = [block([1], op(81, 0, 0, 1, 0, 2, 0)),
               block([], op(1, 4, 7), op(80, 0, 3, 0)),
               block([], op(1, 4, 8), op(80, 0, 3, 0)),
               block([], op(12, 4, 1, 2), op(82, 0, 3))]
    yield 'non-dominating-diamond', False, image(diamond, [1])
    phi = diamond[:1] + [block([], op(1, 4, 7), op(80, 0, 3, 1, 1)),
                         block([], op(1, 4, 8), op(80, 0, 3, 1, 2)),
                         block([4], op(82, 0, 3))]
    yield 'diamond-parameters', True, image(phi, [1])
    # A sibling's parameter cannot be used by an edge on another branch.
    yield 'edge-sibling-use', False, image(phi[:1] + [
        block([], op(1, 4, 7), op(80, 0, 3, 1, 2)), *phi[2:]], [1])
    yield 'wrong-edge-arity', False, image(diamond[:3] + [
        block([4], op(82, 0, 3))], [1])
    yield 'loop-parameter', True, image([
        block([1], op(1, 4, 7), op(80, 0, 1, 1, 1)),
        block([4], op(81, 0, 0, 1, 1, 2, 2, 1, 2)),
        block([4], op(82, 0, 3))], [1])
    yield 'entry-dominates', True, image([
        block([4], op(80, 0, 1, 0)), block([], op(82, 0, 0))], [4])
    yield 'edge-uses-source', False, image([
        block([], op(1, 4, 7), op(80, 0, 1, 1, 1)),
        block([4], op(82, 0, 1))])
    for returned, valid in ((1, True), (2, False)):
        yield f'void-defines-no-id-{returned}', valid, image([
            block([4], op(61, 0, 77), op(12, 4, 0, 0), op(82, 0, returned))], [4])
    yield 'undefined-branch-condition', False, image([
        block([1], op(81, 0, NONE, 1, 0, 1, 0)),
        block([], op(82))], [1], 0)
    for target in (0, 2, NONE):
        yield f'bad-target-{target}', False, image([
            block([], op(80, 0, target, 0)), block([], op(82))], result=0)
    yield 'unreachable', False, image([block([], op(82)), block([], op(82))], result=0)
    yield 'no-blocks', False, image([], result=0)
    yield 'empty-block', False, image([block([])], result=0)
    yield 'early-return', False, image([block([], op(82), op(82))], result=0)
    yield 'missing-terminator', False, image([block([], op(1, 4, 7))])
    yield 'entry-scope-exit', False, image([
        block([], op(87, 0, 1, 0)), block([], op(82))], result=0)
    yield 'branch-count-overflow', False, image([
        block([1], op(81, 0, 0, 1, NONE, 1, 0)), block([], op(82))], [1], 0)


def check(executable, work, production=False):
    total = 0
    for name, valid, data in fixtures():
        saved = work / ('ssa-' + name + '.zx')
        saved.write_bytes(data)
        readers = [[str(executable), str(saved)]]
        if production:
            readers.append([str(ROOT / 'build/ziran-compile'), 'inspect', str(saved), '--graph'])
        for reader in readers:
            result = subprocess.run(reader, cwd=ROOT, capture_output=True,
                                    text=True, timeout=30)
            assert (result.returncode == 0) == valid, (name, reader, result.stderr)
            assert 'Sanitizer' not in result.stderr, (name, result.stderr)
        total += 1
    return total


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--production', action='store_true')
    args = parser.parse_args()
    cache = Path.home() / '.cache/ziran/tests'
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='ssa-', dir=cache) as temporary:
        work = Path(temporary)
        cc = os.environ.get('CC', 'cc')
        flags = [cc, '-std=c99', '-pedantic-errors', '-O1', '-g', '-Wall', '-Wextra',
                 '-Werror', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                 '-fno-pie', '-no-pie', '-Isrc']
        for source in ('ssa', 'wire-framing'):
            subprocess.run([*flags, f'tests/zx-image/{source}.c', '-o', str(work / source)],
                           cwd=ROOT, check=True)
        subprocess.run([str(work / 'ssa')], check=True)
        count = check(work / 'wire-framing', work, args.production)
    print(f'PASS {count} SSA image fixtures; ASan/UBSan; ' +
          ('standalone and production readers' if args.production else 'standalone reader'))


if __name__ == '__main__':
    main()
