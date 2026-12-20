#!/usr/bin/env python3
"""Pure C99 import/capability fixtures; --production needs the compiler slot."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
NONE = 0xffffffff


def words(*values):
    return struct.pack('<' + 'I' * len(values), *values)


def image(revision, texts=None, signatures=None, imports=None, binding=(11, [0]),
          count=None, byte_pool=False):
    if texts is None:
        texts = ['m', 'zx.native', 'test.operation', '1', 'zx.service',
                 'zx.value-service', 'zx.android-service', 'zx.android-value-service',
                 'test.operation']
    if signatures is None:
        signatures = [([], 0, 0), ([8], 8, 1)]
    if imports is None:
        imports = [(1, 2, 3, 1)]
    body = words(len(texts))
    for text in texts:
        encoded = text.encode('utf-16le', errors='surrogatepass')
        body += words(len(encoded) // 2) + encoded
        body += bytes(-len(body) % 4)
    body += words(1, 1) + b'x\0\0\0' if byte_pool else words(0)
    body += words(len(signatures))
    for parameters, result, convention in signatures:
        body += words(len(parameters), *parameters, result, convention)
    if revision == 2:
        body += words(0)
    import_at = 16 + len(body)
    body += words(len(imports) if count is None else count)
    body += words(*(word for record in imports for word in record))
    body += words(1, 0, 0, 0, 0, 0)  # one module, no slots/exports
    operations = [82]
    if binding is not None:
        result, operands = binding
        operations = [52 | result << 8 | len(operands) << 16, *operands, 82]
    body += words(1, 0, 0, 0, 0, 1, 0, 1 + (binding is not None), *operations)
    body += words(0, 0, NONE, NONE, 0)
    return b'ZX01' + words(revision, len(body) + 16, 0) + body, import_at


def fixtures():
    for revision in (1, 2):
        def case(name, valid, **arguments):
            return f'rev{revision}-{name}', valid, image(revision, **arguments)[0]

        yield case('no-imports', True, imports=[], binding=None)
        yield case('unused-import', True, binding=None)
        for interface in (1, 4, 5, 6, 7):
            yield case(f'provider-{interface}', True, imports=[(interface, 2, 3, 1)])
        yield case('different-providers', True,
                   imports=[(1, 2, 3, 1), (4, 2, 3, 1), (5, 2, 3, 1)])
        for records in ([(1, 2, 3, 1), (1, 2, 3, 1)],
                        [(1, 2, 3, 1), (1, 8, 3, 1)],
                        [(4, 2, 3, 1), (6, 8, 3, 1)],
                        [(7, 2, 3, 1), (5, 8, 3, 1)]):
            yield case(f'duplicate-{records[0][0]}-{records[1][0]}-{records[1][1]}',
                       False, imports=records)
        for field in range(4):
            for bad in (9 if field != 3 else 2, NONE):
                record = [1, 2, 3, 1]
                record[field] = bad
                yield case(f'index-{field}-{bad}', False, imports=[record])
        base = ['m', 'zx.native', 'test.operation', '1']
        for field, value in ((1, 'zx.unknown'), (1, 'zx.android-native'),
                             (1, 'zx.native\0'), (3, ''), (3, '2'), (3, '1\0'),
                             (2, ''), (2, 'test\0operation')):
            texts = base[:]
            texts[field] = value
            yield case(f'bad-name-{field}-{value!r}', False, texts=texts)
        for value in ('α.操作', '\ud800', 'test.operation', 'Test.operation'):
            yield case(f'exact-units-{value!r}', True,
                       texts=base + [value], imports=[(1, 4, 3, 1)])
        yield case('no-normalization', True, texts=base + ['é', 'e\u0301'],
                   imports=[(1, 4, 3, 1), (1, 5, 3, 1)])
        yield case('hash-collision', True, texts=base + ['a', 'e'],
                   imports=[(1, 4, 3, 1), (1, 5, 3, 1)])
        yield case('duplicate-after-collision', False, texts=base + ['a', 'g', 'a'],
                   imports=[(1, 4, 3, 1), (1, 5, 3, 1), (1, 6, 3, 1)])
        for parameters, result, convention in (([], 8, 1), ([8, 8], 8, 1),
                                                ([4], 8, 1), ([8], 0, 1),
                                                ([8], 4, 1), ([8], 8, 0),
                                                ([8], 8, 2), ([8], 8, 3),
                                                ([8], 8, NONE)):
            yield case(f'signature-{parameters}-{result}-{convention}', False,
                       signatures=[([], 0, 0), (parameters, result, convention)])
        for name, binding, records in (
                ('unbound', (11, [0]), []), ('outside', (11, [1]), None),
                ('max', (11, [NONE]), None), ('missing', (11, []), None),
                ('extra', (11, [0, 0]), None), ('wrong-result', (8, [0]), None)):
            yield case(f'bind-{name}', False, binding=binding, imports=records)
        yield case('byte-as-text', False, imports=[(1, 9, 3, 1)], byte_pool=True)
        yield case('count-overflow', False, imports=[], count=NONE, binding=None)
        full, start = image(revision)
        for stop in range(start, start + 20):
            truncated = bytearray(full[:stop])
            struct.pack_into('<I', truncated, 8, len(truncated))
            yield f'rev{revision}-truncated-{stop - start}', False, truncated


def check(executable, work, production=False):
    count = 0
    for name, valid, data in fixtures():
        saved = work / (f'capability-{count}.zx')
        saved.write_bytes(data)
        readers = [[str(executable), str(saved)]]
        if production:
            readers.append([str(ROOT / 'build/ziran-compile'), 'inspect', str(saved), '--graph'])
        for reader in readers:
            result = subprocess.run(reader, cwd=ROOT, capture_output=True, text=True, timeout=30)
            assert (result.returncode == 0) == valid, (name, reader, result.stderr)
            assert 'Sanitizer' not in result.stderr, (name, result.stderr)
            if valid:
                json.loads(result.stdout)
        count += 1
    return count


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--production', action='store_true')
    args = parser.parse_args()
    cache = Path.home() / '.cache/ziran/tests'
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='capabilities-', dir=cache) as temporary:
        work = Path(temporary)
        executable = work / 'wire-framing'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c99', '-pedantic-errors',
                        '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                        '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                        '-fno-pie', '-no-pie', '-Isrc',
                        'tests/zx-image/wire-framing.c', '-o', str(executable)],
                       cwd=ROOT, check=True)
        count = check(executable, work, args.production)
    print(f'PASS {count} capability fixtures; ASan/UBSan; ' +
          ('standalone and production readers' if args.production else 'standalone reader'))


if __name__ == '__main__':
    main()
