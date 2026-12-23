#!/usr/bin/env python3
"""Find the parents that an image names for its classes."""
import json
import struct

from js_json_adapter import ROOT, run

FEATURE = 16
TABLE = ((128, 'make_base', 0, ('constructor', 'shared')),
         (129, 'make_derived', 128, ('constructor', 'own')),
         (130, 'make_late', 0, ('fine',)),
         (131, 'make_cycle', 0, ('fine',)))


def words(*values):
    return struct.pack(f'<{len(values)}I', *values)


def texts(data):
    """The number of each ASCII text of the image."""
    found, at = {}, 20
    for number in range(struct.unpack_from('<I', data, 16)[0]):
        head, = struct.unpack_from('<I', data, at)
        size = head & ~1 if head & 1 else head // 2
        if not head & 1:
            found[data[at + 4:at + 4 + size].decode('ascii')] = number
        at += 4 + size + -size % 4
    return found


def name_parents(image, table):
    details = json.loads(run('build/ziran-compile', 'inspect', str(image), '--details'))
    functions = {f['name']: i for i, f in enumerate(details['functionTable'])}
    data = image.read_bytes()
    numbers = texts(data)
    added = words(len(table))
    for kind, maker, base, names in table:
        names = sorted(numbers[name] for name in names)
        added += words(kind, functions[maker], base, len(names), *names)
    features, = struct.unpack_from('<I', data, 12)
    head = data[:8] + words(len(data) + len(added), features | FEATURE)
    image.write_bytes(head + data[16:] + added)


def main():
    image = ROOT / 'build/parents.zx'
    run('build/ziran-compile', 'build', 'tests/zx-image/parents.c', '-o', str(image))
    name_parents(image, TABLE)
    found = run('build/ziran-run', str(image))
    expected = (ROOT / 'tests/zx-image/parents.txt').read_text()
    if found != expected:
        raise AssertionError(found)
    print('PASS parents of classes')


if __name__ == '__main__':
    main()
