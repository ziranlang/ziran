"""Round-trip three in-memory instruction layouts and compare transfer sizes."""

import argparse
import gzip
import hashlib
import json
import struct
import subprocess
import zlib
from pathlib import Path

from size import REPORT, ROOT, aligned

SNAPSHOT = REPORT.with_name('zx01-storage.json')
MODELS = ('common_width', 'unsigned_leb128', 'short_header')
WORD = struct.Struct('<I')
HALF = struct.Struct('<H')


def leb(value):
    result = bytearray()
    while value > 127:
        result.append(128 | (value & 127))
        value >>= 7
    result.append(value)
    return result


def read_leb(data, pos):
    value = 0
    for shift in range(0, 35, 7):
        byte = data[pos]
        pos += 1
        value |= (byte & 127) << shift
        if byte < 128 and value < 1 << 32:
            return value, pos
    raise ValueError('Invalid u32 in benchmark stream')


def encode(header, args):
    op, kind, n = header & 255, (header >> 8) & 255, len(args)
    if op >= 128 or kind >= 32:
        raise ValueError('Opcode or type exceeds the short model')
    largest = max(args, default=0)
    code = 0 if largest < 256 else 1 if largest < 65536 else 2
    payload = struct.pack(f'<{n}{"BHI"[code]}', *args)
    common = WORD.pack(op | kind << 8 | min(n, 16383) << 16 | code << 30)
    variable = bytearray(WORD.pack(header))
    if n >= 65535:
        variable.extend(WORD.pack(n))
    for arg in args:
        variable.extend(leb(arg))
    short = HALF.pack(op | kind << 7 | code << 12 | min(n, 3) << 14)
    return (common + (WORD.pack(n) if n >= 16383 else b'') + payload, variable,
            short + (leb(n) if n >= 3 else b'') + payload)


def decode(model, data, count):
    """Recover ordinary ZX01 words without looking at original operands or lengths."""
    result = bytearray()
    pos = 0
    for _ in range(count):
        if model == 'short_header':
            h, = HALF.unpack_from(data, pos)
            pos += 2
            op, kind, width, n = h & 127, (h >> 7) & 31, (h >> 12) & 3, h >> 14
            if n == 3:
                n, pos = read_leb(data, pos)
        else:
            h, = WORD.unpack_from(data, pos)
            pos += 4
            op, kind = h & 255, (h >> 8) & 255
            maximum = 16383 if model == 'common_width' else 65535
            width, n = h >> 30, (h >> 16) & maximum
            if n == maximum:
                n, = WORD.unpack_from(data, pos)
                pos += 4
        result.extend(WORD.pack(op | kind << 8 | min(n, 65535) << 16))
        if n >= 65535:
            result.extend(WORD.pack(n))
        if model == 'unsigned_leb128':
            for _ in range(n):
                value, pos = read_leb(data, pos)
                result.extend(WORD.pack(value))
        else:
            args = struct.unpack_from(f'<{n}{"BHI"[width]}', data, pos)
            pos += n << width
            result.extend(struct.pack(f'<{n}I', *args))
    if pos != len(data):
        raise ValueError('Decoder left trailing bytes')
    return result


def function(data, offset, size):
    words = struct.unpack_from(f'<{size // 4}I', data, offset)
    pos = 5
    bodies = [bytearray(data[offset:offset + 20]) for _ in MODELS]
    for _ in range(words[4]):
        start = pos
        pos += 1 + words[pos]
        count = words[pos]
        pos += 1
        for body in bodies:
            body.extend(data[offset + 4 * start:offset + 4 * pos])
        start = pos
        blocks = [bytearray() for _ in MODELS]
        for _ in range(count):
            h = words[pos]
            pos += 1
            n = h >> 16
            if n == 65535:
                n = words[pos]
                pos += 1
            for block, packed in zip(blocks, encode(h, words[pos:pos + n])):
                block.extend(packed)
            pos += n
        for model, block, body in zip(MODELS, blocks, bodies):
            if decode(model, block, count) != data[offset + 4 * start:offset + 4 * pos]:
                raise ValueError(f'{model} failed to recover the original block at {offset + 4 * start}')
            body.extend(block)
            body.extend(bytes(aligned(len(block)) - len(block)))
    if pos * 4 != size:
        raise ValueError('Incorrect function boundary')
    return bodies


def measure(compiler, name, expected):
    path = ROOT / name
    info = json.loads(subprocess.check_output([compiler, 'inspect', path, '--details']))
    data = path.read_bytes()
    if (info['format'] != 'ZX01' or info['sha256'] != expected or
            hashlib.sha256(data).hexdigest() != expected):
        raise ValueError(f'Input changed since the instruction census: {name}')
    streams = {model: bytearray() for model in MODELS}
    last = 0
    for item in info['functionTable']:
        offset, size = item['offset'], item['size']
        if offset < last or offset + size > len(data):
            raise ValueError('Invalid function range')
        for stream, body in zip(streams.values(), function(data, offset, size)):
            stream.extend(data[last:offset])
            stream.extend(WORD.pack(len(body)))
            stream.extend(body)
        last = offset + size
    for stream in streams.values():
        stream.extend(data[last:])
        WORD.pack_into(stream, 8, len(stream))
    # These buffers are comparisons only. Never publish them as .zx files.
    return {model: [len(buffer), len(gzip.compress(buffer, compresslevel=9, mtime=0))]
            for model, buffer in {'bytes': data, **streams}.items()}


def check_boundaries():
    for n in (0, 1, 2, 3, 127, 128, 16382, 16383, 65534, 65535, 65536):
        for x in (0, 127, 128, 255, 256, 65535, 65536, 0xffffffff):
            args = (0,) * (n - 1) + (x,) if n else ()
            header = 127 | 31 << 8 | min(n, 65535) << 16
            raw = WORD.pack(header) + (WORD.pack(n) if n >= 65535 else b'') + struct.pack(f'<{n}I', *args)
            for mode, block in zip(MODELS, encode(header, args)):
                if decode(mode, block, 1) != raw:
                    raise ValueError(f'Round-trip failure for {mode} at {n}, {x}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', type=Path, default=ROOT / 'build/ziran-compile')
    parser.add_argument('--json', action='store_true', help='Print measurements instead of checking the snapshot')
    options = parser.parse_args()
    check_boundaries()
    report = {'zlib': zlib.ZLIB_RUNTIME_VERSION, 'columns': ['stored', 'gzip-9']}
    for group, census in json.loads(REPORT.read_bytes()).items():
        rows = {name: measure(options.compiler.resolve(), name, digest)
                for name, digest in census['inputs'].items()}
        totals = {key: [sum(item[key][i] for item in rows.values()) for i in (0, 1)]
                  for key in ('bytes', *MODELS)}
        if any(pair[0] != census['totals'][key] for key, pair in totals.items()):
            raise ValueError(f'{group}: materialized lengths disagree with the independent census')
        report[group] = {'images': rows, 'totals': totals}
    if options.json:
        print(json.dumps(report, indent=2))
    elif report != json.loads(SNAPSHOT.read_bytes()):
        raise SystemExit('Storage measurements changed. Check the zlib version and compare --json.')
    else:
        print('All seven images matched the census and gzip snapshot. Every instruction block round-tripped.')


if __name__ == '__main__':
    main()
