#!/usr/bin/env python3
"""Descriptor fixtures usable without a compiler/runtime; --production checks both."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import re

ROOT = Path(__file__).resolve().parents[2]
NONE = 0xffffffff


def words(*values):
    return struct.pack('<' + 'I' * len(values), *values)


def image(revision, records, export=NONE, count=None, byte_pool=False):
    # Name, numeric and boolean spellings; one signature, module/global/export
    # and capture-free initializer. Literal texts are meaningful to consumers.
    body = words(3, 1) + b'm\0\0\0' + words(1) + b'1\0\0\0'
    body += words(4) + 'true'.encode('utf-16le')
    body += words(1, 1) + b'x\0\0\0' if byte_pool else words(0)
    body += words(1, 0, 0, 0)
    if revision == 2:
        body += words(len(records) if count is None else count)
        body += words(*(w for record in records for w in record))
    body += words(0, 1, 0, 0, 0, 1, 8, 1, 0, 0, export)
    body += words(1, 0, 0, 0, 0, 1, 0, 1, 82, 0, 0, NONE, NONE, 0)
    return b'ZX01' + words(revision, len(body) + 16, 0) + body


def fixtures():
    records = [[0, 1], [1, 0], [2, NONE, 1, 0, 2, 3],
               [3, 1, 2, 0, 0x13, 1], [4, 2, 0, 4], [5, 0],
               [6, 0, 4], [7, 1, 1], [7, 2, 2], [7, 3, 0]]
    starts = []
    size = 0
    for record in records:
        starts.append(size)
        size += len(record)
    yield 'revision1-untyped', True, image(1, [])
    yield 'revision1-typed', False, image(1, [], 0)
    yield 'revision2-empty', True, image(2, [])
    yield 'revision2-empty-typed', False, image(2, [], 0)
    yield 'revision2-all-tags-untyped', True, image(2, records)
    for revision, data in ((1, image(2, records)), (2, image(1, []))):
        changed = bytearray(data)
        struct.pack_into('<I', changed, 4, revision)
        yield f'revision-table-mismatch-{revision}', False, changed
    # Runtime strings also store byte blobs; descriptor names and literals
    # must use the wire text pool rather than that combined runtime pool.
    for record, field in ((2, 1), (2, 3), (5, 1), (6, 1), (7, 2)):
        changed = [row[:] for row in records]
        changed[record][field] = 3
        yield f'bytes-as-text-{record}-{field}', False, image(2, changed, byte_pool=True)
    for start in starts:
        yield f'export-start-{start}', True, image(2, records, start)
    for offset in range(size + 1):
        if offset not in starts:
            yield f'export-interior-{offset}', False, image(2, records, offset)
    # Every child-bearing shape must reject interior, self, forward and none.
    for record, field in ((1, 1), (2, 4), (3, 2), (3, 3), (4, 2), (6, 2)):
        for ref in (1, starts[record], size, NONE):
            changed = [row[:] for row in records]
            changed[record][field] = ref
            yield f'reference-{record}-{field}-{ref}', False, image(2, changed)
    for record, field, value in ((0, 0, 0x10000), (0, 0, 8), (0, 1, 16),
                                  (2, 1, 3), (2, 3, 3), (2, 5, 4),
                                  (3, 1, NONE), (3, 4, 4), (3, 5, 2),
                                  (4, 1, NONE), (5, 1, 3), (6, 1, NONE),
                                  (7, 1, 0), (7, 1, 4), (7, 2, 3)):
        changed = [row[:] for row in records]
        changed[record][field] = value
        yield f'bad-word-{record}-{field}-{value}', False, image(2, changed)
    yield 'count-overflow', False, image(2, [], count=NONE)
    for arity in (0, 1, 31, 32, 33):
        for mask in (0, 1, 0x80000000, NONE):
            function = [3, arity] + [0] * (arity + 1) + [0x10, mask]
            valid = arity >= 32 or mask < 2 ** arity
            yield f'mask-{arity}-{mask}', valid, image(2, [[0, 0], function], 2)
    # Truncate every byte of every tag, preserving container length. A huge
    # count or missing optional mask must fail before an out-of-bounds read.
    full = image(2, records)
    begin = 68  # descriptor table count follows text/bytes/signatures
    end = begin + 4 + size * 4
    for stop in range(begin, end):
        truncated = bytearray(full[:stop])
        struct.pack_into('<I', truncated, 8, len(truncated))
        yield f'truncated-{stop}', False, truncated
    yield from callable_properties()


def callable_properties():
    # Every descriptor kind precedes the callable. Only direct OBJECT starts
    # qualify; aliases and words that happen to contain tag 2 are not objects.
    records = [[0, 2], [1, 0], [2, NONE, 0], [5, 0], [6, 0, 4],
               [7, 1, 1], [4, 1, 4], [3, 0, 0, 0], [2, NONE, 1, 0, 18, 3]]
    start = sum(map(len, records))
    assert start == 28

    def function(arity, flags, mask=0, properties=4):
        result = [3, arity, *([0] * (arity + 1)), flags]
        if flags & 0x10:
            result.append(mask)
        if flags & 0x20:
            result.append(properties)
        return result

    for arity in (0, 1, 31, 32, 33):
        for flags in (0x20, 0x21, 0x22, 0x23, 0x30, 0x31, 0x32, 0x33):
            masks = (0, 1, 0x80000000, NONE) if flags & 0x10 else (0,)
            for mask in masks:
                for properties in (4, 22):
                    valid = not flags & 0x10 or arity >= 32 or mask < 2 ** arity
                    yield f'callable-properties-{arity}-{flags}-{mask}-{properties}', valid, image(
                        2, records + [function(arity, flags, mask, properties)], start)

    for ref in (*range(start + 1), start + 5, NONE - 1, NONE):
        if ref in (4, 22):
            continue
        yield f'callable-properties-reference-{ref}', False, image(
            2, records + [function(0, 0x20, properties=ref)], start)
    # Even a real OBJECT record later in the table is forbidden.
    yield 'callable-properties-forward-object', False, image(
        2, records + [function(0, 0x20, properties=start + 5), [2, NONE, 0]], start)
    for flags in (4, 8, 0x40, 0x80, 0x10000, NONE):
        yield f'callable-properties-reserved-flags-{flags}', False, image(
            2, records + [function(0, flags | 0x20)], start)
    for flags in (0, 0x10):
        # A trailing properties word requires its flag; it cannot be silently
        # consumed as a second optional word or an extra descriptor field.
        yield f'callable-properties-without-flag-{flags}', False, image(
            2, records + [function(0, flags) + [4]], start)
    yield 'callable-properties-reversed-trailers', False, image(
        2, records + [[3, 0, 0, 0x30, 4, 0]], start)
    yield 'callable-properties-missing-mask', False, image(
        2, records + [[3, 0, 0, 0x30, 4]], start)
    yield 'callable-properties-missing-reference', False, image(
        2, records + [[3, 0, 0, 0x20]], start)
    # A following record may reference the new function's actual start.
    chained = records + [function(0, 0x20), [2, NONE, 1, 0, start, 0],
                         function(1, 0x30, 1, start + 5)]
    yield 'callable-properties-nested-callable', True, image(2, chained, start + 11)
    for flags in (0x20, 0x30):
        record = function(1, flags, 1)
        full = image(2, records + [record], start)
        begin = 72 + 4 * start
        for stop in range(begin, begin + 4 * len(record)):
            truncated = bytearray(full[:stop])
            struct.pack_into('<I', truncated, 8, len(truncated))
            yield f'callable-properties-truncated-{flags}-{stop}', False, truncated
        for offset in range(start + 1, start + len(record)):
            yield f'callable-properties-export-interior-{flags}-{offset}', False, image(
                2, records + [record], offset)


def check(executable, work, production=False):
    total = 0
    for name, valid, data in fixtures():
        saved = work / (name + '.zx')
        saved.write_bytes(data)
        readers = [[str(executable), str(saved)]]
        if production:
            readers.append([str(ROOT / 'build/ziran-compile'), 'inspect', str(saved), '--graph'])
        for reader in readers:
            result = subprocess.run(reader, cwd=ROOT, capture_output=True,
                                    text=True, timeout=30)
            assert result.returncode == (0 if valid else 1), (name, reader, result.stderr)
            assert 'Sanitizer' not in result.stderr, (name, result.stderr)
            if valid and '--graph' in reader:
                graph = json.loads(result.stdout)['graph']
                assert graph['imports'] == [], (name, graph['imports'])
                assert len(graph['modules']) == len(graph['functions']) == 1, name
        total += 1
    return total


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--production', action='store_true')
    args = parser.parse_args()
    cache = Path.home() / '.cache/ziran/tests'
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='descriptors-', dir=cache) as temporary:
        work = Path(temporary)
        executable = work / 'wire-framing'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c99', '-pedantic-errors',
                        '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                        '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                        '-fno-pie', '-no-pie', '-Isrc',
                        'tests/zx-image/wire-framing.c', '-o', str(executable)],
                       cwd=ROOT, check=True)
        dependencies = subprocess.check_output(
            [os.environ.get('CC', 'cc'), '-std=c99', '-Isrc', '-MM',
             'tests/zx-image/wire-framing.c'], cwd=ROOT, text=True)
        headers = set(re.findall(r'src/[^\s\\]+', dependencies))
        assert headers == {'src/zx/wire.h', 'src/zx/descriptors.h', 'src/zx/ssa.h',
                           'src/zx/capabilities.h', 'src/zx/signatures.h',
                           'src/zx/intrinsics01.h', 'src/zx/builtin_ids.h'}, dependencies
        undefined = subprocess.check_output(['nm', '-u', str(executable)], text=True)
        assert not re.search(r'\b(?:zx_|ziran_)\w+', undefined), undefined
        count = check(executable, work, args.production)
    print(f'PASS {count} descriptor fixtures; ASan/UBSan; ' +
          ('standalone and production readers' if args.production else 'standalone reader'))


if __name__ == '__main__':
    main()
