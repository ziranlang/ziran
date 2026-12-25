"""Selected wire-format requirements exercised through the zip C99 API."""
import ctypes as c
import hashlib
from pathlib import Path
import struct
import subprocess
import zlib

ZIP = Path(__file__).resolve().parents[3] / 'modules/zip'
FILES = ('codecs.c', 'codecs.h', 'deflate.c', 'deflate.h', 'archive.h')
VERSION = 'RFC 1951, 1950, 1952 and LZ4 block v1.10.0'
SOURCES = [dict(name=name, version=version, url=f'https://www.rfc-editor.org/rfc/rfc{number}.txt',
                sha256=digest, license='See RFC copyright statement')
           for number, name, version, digest in [
    (1951, 'DEFLATE', '1.3', '5ebf4b5b7fe1c3a0c0ab9aa3ac8c0f3853a7dc484905e76e03b0b0f301350009'),
    (1950, 'ZLIB', '3.3', '8f0475a5c984657bf26277f73df9456c9b97f175084f0c1748f1eb1f0b9b10b9'),
    (1952, 'GZIP', '4.3', '164ef0897b4cbec63abf1b57f069f3599bd0fb7c72c2a4dee21bd7e03ec9af67')]]
SOURCES.append(dict(name='LZ4 block format', version='1.10.0', license='See LZ4 repository license',
                    url='https://raw.githubusercontent.com/lz4/lz4/v1.10.0/doc/lz4_Block_format.md',
                    sha256='dce3c34a8738c44ed1dffb48c73e30297fca98ba7881408dc228865912c9a42e'))
RAW, ZLIB, GZIP, LZ4 = range(4)  # ZcFormat in codecs.h
WINDOW = (-15, 15, 31)


def fixtures():
    rows = []

    def add(fmt, key, name, operation='decode'):
        source = SOURCES[fmt]
        rows.append(dict(id=source['name'].lower().split()[0] + '-' + key, category=source['name'],
                         name=name, url=source['url'], operation=operation, format=fmt, key=key))

    for fmt in range(4):
        add(fmt, 'encode', 'Encode empty, binary and repetitive inputs for independent decoding', 'encode')
        add(fmt, 'decode', 'Decode independently encoded empty, binary and repetitive inputs')
    add(RAW, 'stored', '§3.2.4 Stored block with 65535 bytes and ignored alignment bits')
    add(RAW, 'fixed', '§3.2.6 Fixed Huffman codes with overlapping matches')
    add(RAW, 'dynamic', '§3.2.7 Dynamic Huffman codes and repeated lengths')
    add(RAW, 'window', '§3.2.5 Cross-block match at distance 32768, length 258')
    add(RAW, 'reserved', '§3.2.3 Reject reserved block type', 'reject')
    add(RAW, 'length', '§3.2.4 Reject incorrect NLEN', 'reject')
    add(RAW, 'distance', '§3.2.5 Reject distance before history', 'reject')
    add(RAW, 'end', '§3.2.3 Reject missing final block', 'reject')
    add(RAW, 'tree', '§3.2.7 Literal-only dynamic block with no distance codes')
    add(ZLIB, 'level', '§2.2 Accept all four FLEVEL hints')
    add(ZLIB, 'method', '§2.3 Reject unknown CM with valid FCHECK', 'reject')
    add(ZLIB, 'window', '§2.2 Reject CINFO above seven with valid FCHECK', 'reject')
    add(ZLIB, 'check', '§2.3 Reject incorrect FCHECK', 'reject')
    add(ZLIB, 'adler', '§2.3 Reject incorrect Adler-32', 'reject')
    add(ZLIB, 'dict', '§2.3 Reject unknown preset dictionary', 'reject')
    add(GZIP, 'members', '§2.2 Concatenated members including an empty member')
    add(GZIP, 'optional', '§2.3.1 Extra subfield, filename, comment and header CRC')
    add(GZIP, 'flags', '§2.3.1.2 Reject reserved flags', 'reject')
    add(GZIP, 'header', '§2.3.1 Reject incorrect FHCRC', 'reject')
    add(GZIP, 'crc', '§2.3.1 Reject incorrect CRC32', 'reject')
    add(GZIP, 'size', '§2.3.1 Reject incorrect ISIZE', 'reject')
    add(LZ4, 'literal', 'Literal length extension at exactly 15 bytes')
    add(LZ4, 'overlap', 'Offset one with extended match length and five final literals')
    add(LZ4, 'offset', 'Reject zero match offset', 'reject')
    return rows


def packed(data, window, **options):
    encoder = zlib.compressobj(wbits=window, **options)
    return encoder.compress(data) + encoder.flush()


def vectors(lz4):
    binary = bytes(range(256)) * 400
    run = b'a' * 70000
    corpus = [b'', binary, run]
    for fmt, window in enumerate(WINDOW):
        yield (fmt, 'decode'), [(packed(data, window), data) for data in corpus]
    blocks = []
    for data in corpus:
        buf = c.create_string_buffer(lz4.LZ4_compressBound(len(data)))
        size = lz4.LZ4_compress_default(data, buf, len(data), len(buf))
        if size <= 0:
            raise ValueError('liblz4 compression failed')
        blocks.append((buf.raw[:size], data))
    yield (LZ4, 'decode'), blocks
    for fmt in range(4):
        inputs = corpus
        if fmt == LZ4:
            # Exercise both sides of the 16-bit position table cutoff, including
            # matches near the end of a block after many distinct probes.
            prefix = bytes((i * i // 257 + i) % 256 for i in range(65536))
            inputs = corpus + [prefix[:n - 64] + prefix[32768:32832] for n in (65535, 65536)]
        yield (fmt, 'encode'), [(data, data) for data in inputs]

    fixed = packed(run, -15, strategy=zlib.Z_FIXED)
    dynamic = packed(binary, -15)
    if fixed[0] & 6 != 2 or dynamic[0] & 6 != 4:
        raise ValueError('Reference encoder changed block types')
    yield (RAW, 'tree'), [(literal_tree(), b'\0')]
    yield (RAW, 'fixed'), [(fixed, run)]
    yield (RAW, 'dynamic'), [(dynamic, binary)]
    yield (RAW, 'stored'), [(bytes.fromhex('f9ffff0000') + binary[:65535], binary[:65535])]
    # Final fixed block: symbol 285, distance code 29, 13 extra bits, EOB.
    bits = '110' + '11000101' + '11101' + '1' * 13 + '0' * 7
    tail = int(bits[::-1], 2).to_bytes(5, 'little')
    yield (RAW, 'window'), [(bytes.fromhex('000080ff7f') + binary[:32768] + tail, binary[:33026])]
    for key, wire in [('reserved', '07'), ('length', '0100000000'), ('distance', '030200'),
                      ('end', '000000ffff')]:
        yield (RAW, key), [(bytes.fromhex(wire), None)]

    def header(cmf, flg):
        return bytes([cmf, flg + (-(256 * cmf + flg) % 31)])

    data = b'wire format'
    stream = packed(data, 15)
    yield (ZLIB, 'level'), [(header(120, i << 6) + stream[2:], data) for i in range(4)]
    yield (ZLIB, 'method'), [(header(119, 0) + stream[2:], None)]
    yield (ZLIB, 'window'), [(header(136, 0) + stream[2:], None)]
    yield (ZLIB, 'dict'), [(packed(data, 15, zdict=data), None)]
    yield (ZLIB, 'check'), [(flip(stream, 1), None)]
    yield (ZLIB, 'adler'), [(flip(stream, -1), None)]
    member = packed(data, 31)
    yield (GZIP, 'members'), [(member + packed(b'', 31) + member, data * 2)]
    head = member[:3] + b'\x1e' + member[4:10] + b'\x05\0XY\x01\0xfile\0comment\0'
    optional = head + struct.pack('<H', zlib.crc32(head) & 65535) + member[10:]
    yield (GZIP, 'optional'), [(optional, data)]
    yield (GZIP, 'header'), [(flip(optional, len(head)), None)]
    yield (GZIP, 'flags'), [(member[:3] + b'\x20' + member[4:], None)]
    yield (GZIP, 'crc'), [(flip(member, -8), None)]
    yield (GZIP, 'size'), [(flip(member, -4), None)]
    yield (LZ4, 'literal'), [(b'\xf0\0' + binary[:15], binary[:15])]
    yield (LZ4, 'overlap'), [(b'\x1fa\x01\0\xff\0\x50abcde', run[:275] + b'abcde')]
    yield (LZ4, 'offset'), [(b'\x1fa\0\0\xff\0\x50abcde', None)]


def flip(data, index):
    buf = bytearray(data)
    buf[index] ^= 1
    return bytes(buf)


def literal_tree():
    # HLIT=257, HDIST=1, HCLEN=18. Length symbols 18, 0, 1 use codes 0, 10, 11.
    bits = '101' + '0' * 10 + '0111'
    bits += '000000100010' + '000' * 13 + '010'
    # Literal 0 and EOB have length one, 138 + 117 intervening zeros.
    bits += '11' + '0' + '1111111' + '0' + '0101011' + '11' + '10' + '01'
    return int(bits[::-1], 2).to_bytes((len(bits) + 7) // 8, 'little')


def reference(fmt, wire, size, lz4):
    if fmt == LZ4:
        buf = c.create_string_buffer(size + 1)
        n = lz4.LZ4_decompress_safe(wire, buf, len(wire), size)
        return buf.raw[:n] if n >= 0 else None
    if not wire:
        return None
    out = b''
    try:
        while wire:
            decoder = zlib.decompressobj(WINDOW[fmt])
            out += decoder.decompress(wire)
            if not decoder.eof or (decoder.unused_data and fmt != GZIP):
                return None
            wire = decoder.unused_data
        return out
    except zlib.error:
        return None


def execute(rows, scratch):
    library = scratch / 'zip.so'
    subprocess.run(['cc', '-std=c99', '-O2', '-fPIC', '-shared', 'codecs.c', 'deflate.c',
                    '-o', library], cwd=ZIP, check=True)
    codec = c.CDLL(str(library))
    free = c.CDLL(None).free
    free.argtypes = [c.c_void_p]
    free.restype = None
    for fn, arg in [(codec.zc_compress, c.c_int), (codec.zc_decompress, c.c_size_t)]:
        fn.argtypes = [c.c_int, c.c_char_p, c.c_size_t, arg, c.POINTER(c.c_size_t)]
        fn.restype = c.c_void_p
    lz4 = c.CDLL('liblz4.so.1')
    lz4.LZ4_versionString.restype = c.c_char_p
    cases = dict(vectors(lz4))
    results = []
    for row in rows:
        fmt, key = row['format'], row['key']
        if row['operation'] == 'untested':
            continue
        errors = []
        samples = cases.pop((fmt, key))
        for wire, expected in samples:
            if (expected is None) != (row['operation'] == 'reject'):
                raise ValueError(f'Incorrect expectation for {key}')
            size = len(expected) if expected is not None else 280
            encode = key == 'encode'
            if not encode:
                # liblz4 may accept offset zero despite the block specification.
                if not (fmt == LZ4 and key == 'offset') and reference(fmt, wire, size, lz4) != expected:
                    raise ValueError(f'Invalid reference vector {row["id"]}')
                if fmt == LZ4:
                    wire = struct.pack('<I', size) + wire
            for level in ([0, 1, 6, 9] if encode else [None]):
                n = c.c_size_t()
                fn = codec.zc_compress if encode else codec.zc_decompress
                ptr = fn(fmt, wire, len(wire), level if encode else 200000, c.byref(n))
                try:
                    actual = c.string_at(ptr, n.value) if ptr else None
                finally:
                    free(ptr)
                if encode and actual is not None:
                    if fmt == LZ4:
                        actual = actual[4:] if actual[:4] == struct.pack('<I', size) else None
                    if actual is not None:
                        actual = reference(fmt, actual, size, lz4)
                if actual != expected:
                    errors.append(f'{len(wire)} input bytes, level {level}, expected {describe(expected)}, observed {describe(actual)}')
        status = 'fail' if errors else 'pass'
        results.append(dict(id=row['id'], feature=row['id'], status=status,
                            backends={'c99/native': status}, detail='\n'.join(errors) or row['name']))
    if cases:
        raise ValueError(f'Unregistered compression fixtures {cases.keys()}')
    execution = (f'Native C99 zip with Python zlib {zlib.ZLIB_RUNTIME_VERSION} and '
                 f'liblz4 {lz4.LZ4_versionString().decode()}. Encoder levels 0, 1, 6 and 9.')
    return results, {'zip': hashlib.sha256(library.read_bytes()).hexdigest()}, execution


def describe(data):
    return 'rejection' if data is None else f'{len(data)} bytes ({hashlib.sha256(data).hexdigest()[:16]})'
