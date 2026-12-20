"""Measure fixed-width input IDs against distances on the same arithmetic operations."""
import argparse
from collections import Counter
import gzip
import hashlib
import json
from pathlib import Path
import struct
import subprocess

from size import REPORT, ROOT, aligned
from storage import WORD, decode, encode

OUTPUT = REPORT.with_name('zx01-distances.json')


def change_basis(next_id, args):
    # An involution over u32. A later serialized definition stays representable.
    return tuple((next_id - 1 - arg) & 0xffffffff for arg in args)


def restore(data, first_id):
    words = list(struct.unpack(f'<{len(data) // 4}I', data))
    pos = 0
    while pos < len(words):
        h = words[pos]
        pos += 1
        count = h >> 16
        if count == 65535:
            count = words[pos]
            pos += 1
        if 12 <= h & 255 <= 26:
            if count != 2:
                raise ValueError('Wrong binary operation arity')
            words[pos:pos + count] = change_basis(first_id, words[pos:pos + count])
        first_id += (h & 0xff00) != 0
        pos += count
    if pos != len(words):
        raise ValueError('Incomplete transformed block')
    return struct.pack(f'<{pos}I', *words)


def pack(data, functions, distances, counts):
    # Fold only operations 12 through 26. They have exactly two value IDs.
    result = bytearray()
    last = 0
    for f in functions:
        start, size = f['offset'], f['size']
        if start < last or size % 4 or start + size > len(data):
            raise ValueError('Invalid function range')
        result.extend(data[last:start])
        last = start + size
        length_at = len(result)
        result.extend(bytes(4))
        result.extend(data[start:start + 20])
        words = struct.unpack_from(f'<{size // 4}I', data, start)
        pos, next_id = 5, 0
        for _ in range(words[4]):
            params = pos
            next_id += words[pos]
            first_id = next_id
            pos += 1 + words[pos]
            count = words[pos]
            pos += 1
            result.extend(data[start + 4 * params:start + 4 * pos])
            block_start = pos
            block = bytearray()
            for _ in range(count):
                h = words[pos]
                pos += 1
                op, kind, n = h & 255, (h >> 8) & 255, h >> 16
                if n == 65535:
                    n = words[pos]
                    pos += 1
                args = words[pos:pos + n]
                pos += n
                if distances and 12 <= op <= 26:
                    args = change_basis(next_id, args)
                encoded = encode(h, args)[2]
                if op == 12 and kind == 4:
                    counts[f'add_{len(encoded)}_bytes'] += 1
                block.extend(encoded)
                next_id += kind != 0
            raw = decode('short_header', block, count)
            if distances:
                raw = restore(raw, first_id)
            if raw != data[start + 4 * block_start:start + 4 * pos]:
                raise ValueError('Arithmetic transform changed a block')
            result.extend(block)
            result.extend(bytes(aligned(len(block)) - len(block)))
        if pos * 4 != size:
            raise ValueError('Function size mismatch')
        WORD.pack_into(result, length_at, len(result) - length_at - 4)
    result.extend(data[last:])
    WORD.pack_into(result, 8, len(result))
    return result


def inspect(compiler, path, digest):
    info = json.loads(subprocess.check_output([compiler, 'inspect', path, '--details']))
    data = path.read_bytes()
    if (info['format'] != 'ZX01' or info['sha256'] != digest or
            hashlib.sha256(data).hexdigest() != digest):
        raise ValueError(f'Input changed since inspection: {path}')
    return data, info['functionTable']


def benchmark(compiler):
    # Include the first forward reference, wraparound and width transitions.
    for head in (0, 1, 2, 255, 256, 65535, 65536, 0xffffffff):
        for value in (0, 1, head, 255, 256, 65535, 65536, 0xffffffff):
            args = (head, value)
            block = encode(0x2040c, change_basis(head, args))[2]
            if restore(decode('short_header', block, 1), head) != struct.pack('<3I', 0x2040c, *args):
                raise ValueError('Distance boundary mismatch')
    census = json.loads(REPORT.read_bytes())
    stored = json.loads(REPORT.with_name('zx01-storage.json').read_bytes())
    result = {}
    for group, sample in census.items():
        variants = {'ids': Counter(), 'distances': Counter()}
        for name, digest in sample['inputs'].items():
            data, functions = inspect(compiler, ROOT / name, digest)
            for mode, counts in variants.items():
                body = pack(data, functions, mode == 'distances', counts)
                counts['bytes'] += len(body)
                counts['gzip_9'] += len(gzip.compress(body, 9, mtime=0))
        ids = variants['ids']
        if [ids['bytes'], ids['gzip_9']] != stored[group]['totals']['short_header']:
            raise ValueError('Storage control mismatch')
        for key in ('add_4_bytes', 'add_6_bytes', 'add_10_bytes'):
            if ids[key] != sample['totals'][key]:
                raise ValueError('Input width census mismatch')
        for counts in variants.values():
            if sum(n for key, n in counts.items() if key.startswith('add_')) != sample['totals']['add_i32']:
                raise ValueError('Addition count mismatch')
        result[group] = variants
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', type=Path, default=ROOT / 'build/ziran-compile')
    parser.add_argument('--json', action='store_true')
    args = parser.parse_args()
    measurements = benchmark(args.compiler.resolve())
    if args.json:
        print(json.dumps(measurements, indent=2))
    elif measurements != json.loads(OUTPUT.read_bytes()):
        raise SystemExit('Distance measurements changed. Inspect --json output.')
    else:
        print('Seven images matched. All arithmetic blocks round-tripped in both layouts.')
