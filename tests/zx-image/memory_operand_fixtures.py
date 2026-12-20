#!/usr/bin/env python3
"""Neutral memory operand types; --production checks the semantic reader too."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
from ssa_fixtures import block, image, op

ROOT = Path(__file__).resolve().parents[2]


def fixtures():
    # Explicit spec types: i32 addresses and selectors; stored values retain
    # their declared kind. These fixtures inspect bodies without executing I/O.
    for kind, result in enumerate((4, 4, 4, 4, 4, 5, 6, 7, 4, 8)):
        for address, valid in ((4, True), (1, False), (7, False), (8, False)):
            yield f'load-{kind}-address-{address}', valid, image([
                block([address], op(47, result, kind, 0), op(82, 0, 1))],
                [address], result)
    for kind, value in enumerate((4, 4, 4, 5, 6, 7, 4, 8)):
        for parameters, valid in (([4, value], True), ([1, value], False),
                                  ([4, 7 if value == 4 else 4], False)):
            yield f'store-{kind}-{parameters}', valid, image([
                block(parameters, op(48, 0, kind, 0, 1), op(82))], parameters, 0)
    counts = (1, 1, 2, 3, 3, 3, 2, 1, 1, 1, 1, 2, 1, 2, 2)
    for selector, count in enumerate(counts):
        parameters = [4] * count
        if selector == 11:  # data: address, dyn bytes
            parameters[1] = 8
        if selector == 12:  # utf8: dyn text
            parameters[0] = 8
        result = (0 if selector in (1, 3, 4, 9, 11) else
                  8 if selector in (7, 13, 14) else 4)
        variants = [(parameters, True)]
        for operand in range(count):
            wrong = parameters[:]
            wrong[operand] = 7
            variants.append((wrong, False))
        for declared, valid in variants:
            returned = op(82, 0, count) if result else op(82)
            yield f'memory-{selector}-{declared}', valid, image([
                block(declared, op(65, result, selector, *range(count)), returned)],
                declared, result)


def check(executable, work, production=False):
    count = 0
    for name, valid, data in fixtures():
        saved = work / (f'memory-operands-{count}.zx')
        saved.write_bytes(data)
        readers = [[str(executable), str(saved)]]
        if production:
            readers.append([str(ROOT / 'build/ziran-compile'), 'inspect', str(saved), '--graph'])
        for reader in readers:
            result = subprocess.run(reader, cwd=ROOT, capture_output=True, text=True, timeout=30)
            assert (result.returncode == 0) == valid, (name, reader, result.stderr)
            assert 'Sanitizer' not in result.stderr, (name, result.stderr)
        count += 1
    return count


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--production', action='store_true')
    args = parser.parse_args()
    cache = Path.home() / '.cache/ziran/tests'
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='memory-operands-', dir=cache) as temporary:
        work = Path(temporary)
        executable = work / 'wire-framing'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c99', '-pedantic-errors',
                        '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                        '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                        '-fno-pie', '-no-pie', '-Isrc',
                        'tests/zx-image/wire-framing.c', '-o', str(executable)],
                       cwd=ROOT, check=True)
        count = check(executable, work, args.production)
    print(f'PASS {count} memory operand fixtures; ASan/UBSan; ' +
          ('standalone and production readers' if args.production else 'standalone reader'))


if __name__ == '__main__':
    main()
