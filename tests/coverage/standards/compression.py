"""Selected wire-format requirements exercised through the zip C99 API."""
import ctypes as c
import hashlib
from pathlib import Path
import random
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
LEVELS = range(-1, 10)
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
    for fmt in range(4):
        for key, label in CORPORA.items():
            add(fmt, 'encode-' + key, 'Encode ' + label + ' at levels 0–9', 'encode')
            add(fmt, 'decode-' + key, 'Decode independent streams for ' + label)
        add(fmt, 'exact', 'API output limit equal to decoded size')
        add(fmt, 'short', 'Reject output exceeding the API limit by one byte', 'reject')
    for fmt in (RAW, ZLIB, GZIP):
        for key in STRATEGIES:
            add(fmt, 'strategy-' + key, 'Decode zlib strategy ' + key)
        for key in ('sync', 'full'):
            add(fmt, key, 'Decode multiple blocks across a ' + key + ' flush')
        add(fmt, 'truncated', 'Reject every incomplete prefix of a complete stream', 'reject')
    add(RAW, 'stored-empty', 'Decode empty stored blocks before a final block')
    add(RAW, 'codes', 'Reject reserved fixed literal/length symbols 286 and 287', 'reject')
    add(RAW, 'reserved-distances', '§3.2.6 Reject fixed distance symbols 30 and 31 after valid history', 'reject')
    add(RAW, 'fixed-alignment', '§3.2.6 Decode all fixed literals across unaligned block boundaries')
    add(RAW, 'incomplete-tree', 'Reject incomplete dynamic Huffman headers', 'reject')
    add(ZLIB, 'cinfo', 'Accept CINFO 0–7 with a short literal payload')
    add(ZLIB, 'bad-methods', 'Reject all unsupported compression methods with valid FCHECK', 'reject')
    add(ZLIB, 'adler-bits', 'Reject single-bit changes in all four Adler-32 bytes', 'reject')
    add(GZIP, 'flags-all', 'Accept all 32 combinations of defined header flags')
    add(GZIP, 'magic', 'Reject incorrect first and second signature bytes', 'reject')
    add(GZIP, 'method', 'Reject unsupported compression methods', 'reject')
    add(GZIP, 'extra-short', 'Reject truncated extra field or length', 'reject')
    add(GZIP, 'unterminated', 'Reject unterminated filename and comment', 'reject')
    add(GZIP, 'late-crc', 'Reject corruption in the final concatenated member', 'reject')
    add(GZIP, 'trailer-bits', 'Reject single-bit changes in CRC32 and ISIZE', 'reject')
    add(LZ4, 'extensions', 'Decode chained literal extensions including exact multiples of 255')
    add(LZ4, 'distances', 'Decode overlapping matches at offsets 1–8')
    add(LZ4, 'maximum', 'Decode a match at the maximum 65535-byte offset')
    for key, label in [('literal-tail', 'truncated literal bytes'), ('offset-tail', 'a partial offset'),
                       ('history', 'an offset before history'), ('length-tail', 'unterminated literal lengths'),
                       ('match-tail', 'unterminated match lengths')]:
        add(LZ4, key, 'Reject ' + label, 'reject')
    return rows


def packed(data, window, **options):
    encoder = zlib.compressobj(wbits=window, **options)
    return encoder.compress(data) + encoder.flush()


CORPORA = {'tiny': 'short inputs of 1–16 bytes', 'literal-boundary': 'literal extension boundaries',
           'window-boundary': '32 KiB history boundaries', 'block-boundary': '64 KiB block boundaries',
           'entropy': 'seeded incompressible bytes', 'mixed': 'alternating runs and binary data',
           'utf8': 'multilingual UTF-8 with embedded NUL bytes'}
STRATEGIES = {'filtered': zlib.Z_FILTERED, 'Huffman only': zlib.Z_HUFFMAN_ONLY,
              'run length': zlib.Z_RLE, 'fixed': zlib.Z_FIXED}


def independent(fmt, data, lz4):
    if fmt != LZ4:
        return packed(data, WINDOW[fmt])
    buf = c.create_string_buffer(lz4.LZ4_compressBound(len(data)))
    size = lz4.LZ4_compress_default(data, buf, len(data), len(buf))
    if size <= 0:
        raise ValueError('liblz4 compression failed')
    return buf.raw[:size]


def extended(length):
    return bytes([255]) * (length // 255) + bytes([length % 255])


def wire_bits(bits):
    return int(bits[::-1], 2).to_bytes((len(bits) + 7) // 8, 'little')


def fixed_literals(data):
    # Canonical Huffman codes in transmission order, followed by end-of-block.
    return ''.join(f'{48 + b:08b}' if b < 144 else f'{256 + b:09b}' for b in data) + '0' * 7


def extra_vectors(lz4):
    rng = random.Random(1951)
    noisy = rng.randbytes(65537)
    test = b'Hello, wire!' * 200 + noisy[:512]
    corpora = {'tiny': [noisy[:n] for n in range(1, 17)],
               'literal-boundary': [noisy[:n] for n in (14, 15, 16, 269, 270, 271, 524, 525, 526)],
               'window-boundary': [noisy[:n] + noisy[:258] for n in (32767, 32768, 32769)],
               'block-boundary': [noisy[:n] for n in (65534, 65535, 65536, 65537)],
               'entropy': [rng.randbytes(n) for n in (129, 1024, 8192, 49152)],
               'mixed': [(b'x' * 4096 + noisy[:1024]) * 15],
               'utf8': ['Αθήνα\0東京🌐العربية'.encode() * 511]}
    for fmt in range(4):
        for key, values in corpora.items():
            yield (fmt, 'encode-' + key), [(v, v) for v in values]
            yield (fmt, 'decode-' + key), [(independent(fmt, v, lz4), v) for v in values]
        for key in ('exact', 'short'):
            samples = [(independent(fmt, v, lz4), v) for v in (b'a', test, noisy)]
            if key == 'exact':
                samples.append((independent(fmt, b'', lz4), b''))
            if fmt == GZIP:
                # The limit covers the sum of all members, including empty ones.
                samples.append((packed(test, 31) + packed(b'', 31) + packed(noisy, 31), test + noisy))
            yield (fmt, key), samples
    for fmt, window in enumerate(WINDOW):
        for key, strategy in STRATEGIES.items():
            yield (fmt, 'strategy-' + key), [(packed(test, window, strategy=strategy), test)]
        for key, mode in [('sync', zlib.Z_SYNC_FLUSH), ('full', zlib.Z_FULL_FLUSH)]:
            obj = zlib.compressobj(wbits=window)
            wire = obj.compress(test) + obj.flush(mode) + obj.compress(test) + obj.flush()
            yield (fmt, key), [(wire, test * 2)]
        stream = packed(b'abcd' * 100, window)
        yield (fmt, 'truncated'), [(stream[:n], None) for n in range(len(stream))]
    yield (RAW, 'stored-empty'), [(bytes.fromhex('000000ffff') * n + packed(test, -15), test) for n in (1, 4)]
    yield (RAW, 'codes'), [(bytes.fromhex(w), None) for w in ('1b03', '1b07')]
    # Start with a stored byte, then issue a length-three match. Vary the
    # remaining input to exercise both full-word and end-of-input decoding.
    yield (RAW, 'reserved-distances'), [
        (bytes.fromhex('000100feff41') + wire_bits('110' + '0000001' + f'{d:05b}' + fixed_literals(tail)), None)
        for d in (30, 31) for tail in (b'', b'x' * 16)]
    # Each extra nine-bit literal shifts the next block by one bit. Set all
    # unused high bits of the final byte to catch reads beyond the end code.
    aligned = []
    for n in range(8):
        prefix = b'\xff' * n
        payload = bytes(range(256)) * 2
        bits = '010' + fixed_literals(prefix) + '110' + fixed_literals(payload)
        aligned.append((wire_bits(bits + '1' * (-len(bits) % 8)), prefix + payload))
    yield (RAW, 'fixed-alignment'), aligned
    yield (RAW, 'incomplete-tree'), [(literal_tree()[:n], None) for n in range(1, 9)]
    def zheader(cmf):
        return bytes([cmf, -256 * cmf % 31]) + packed(b'abc', 15)[2:]
    yield (ZLIB, 'cinfo'), [(zheader(i * 16 + 8), b'abc') for i in range(8)]
    yield (ZLIB, 'bad-methods'), [(zheader(i), None) for i in range(16) if i != 8]
    for fmt, length in [(ZLIB, 4), (GZIP, 8)]:
        wire = packed(test, WINDOW[fmt])
        yield (fmt, 'adler-bits' if fmt == ZLIB else 'trailer-bits'), [
            (wire[:i] + bytes([wire[i] ^ (1 << b)]) + wire[i + 1:], None)
            for i in range(len(wire) - length, len(wire)) for b in range(8)]
    member = packed(test, 31)
    def head(flags):
        return member[:3] + bytes([flags]) + member[4:10]
    def flagged(flags):
        h = head(flags)
        for mask, field in ((4, b'\x05\0XY\x01\0a'), (8, b'file\0'), (16, b'comment\0')):
            if flags & mask:
                h += field
        if flags & 2:
            h += struct.pack('<H', zlib.crc32(h) & 65535)
        return h + member[10:]
    yield (GZIP, 'flags-all'), [(flagged(flags), test) for flags in range(32)]
    yield (GZIP, 'magic'), [(flip(member, i), None) for i in (0, 1)]
    yield (GZIP, 'method'), [(member[:2] + bytes([m]) + member[3:], None) for m in (0, 7, 9, 255)]
    yield (GZIP, 'extra-short'), [(head(4) + v, None) for v in (b'\x01', b'\xff\xffab')]
    yield (GZIP, 'unterminated'), [(head(f) + b'abc', None) for f in (8, 16)]
    yield (GZIP, 'late-crc'), [(member + flip(member, -8), None)]
    yield (LZ4, 'extensions'), [(b'\xf0' + extended(n - 15) + noisy[:n], noisy[:n]) for n in (269, 270, 271, 525, 65535)]
    yield (LZ4, 'distances'), [(bytes([(d << 4) | 12]) + noisy[:d] + b'%c\0\x50abcde' % d,
                                  (noisy[:d] * 17)[:d + 16] + b'abcde') for d in range(1, 9)]
    yield (LZ4, 'maximum'), [(b'\xfc' + extended(65535 - 15) + noisy[:65535] + b'\xff\xff\x50abcde',
                              noisy[:65535] + noisy[:16] + b'abcde')]
    for key, wire in [('literal-tail', '40616263'), ('offset-tail', '106101'), ('history', '18610200506162636465'),
                      ('length-tail', 'f0ffff'), ('match-tail', '1f610100ff')]:
        yield (LZ4, key), [(bytes.fromhex(wire), None)]


def vectors(lz4):
    yield from extra_vectors(lz4)
    binary = bytes(range(256)) * 400
    run = b'a' * 70000
    corpus = [b'', binary, run]
    for fmt, window in enumerate(WINDOW):
        yield (fmt, 'decode'), [(packed(data, window), data) for data in corpus]
    yield (LZ4, 'decode'), [(independent(LZ4, data, lz4), data) for data in corpus]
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
    tail = wire_bits(bits)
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
    return wire_bits(bits)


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
        calls = 0
        samples = cases.pop((fmt, key))
        for wire, expected in samples:
            if (expected is None) != (row['operation'] == 'reject' and key != 'short'):
                raise ValueError(f'Incorrect expectation for {key}')
            size = len(expected) if expected is not None else 280
            encode = row['operation'] == 'encode'
            if not encode:
                # liblz4 may accept offset zero despite the block specification.
                if not (fmt == LZ4 and key == 'offset') and reference(fmt, wire, size, lz4) != expected:
                    raise ValueError(f'Invalid reference vector {row["id"]}')
                if fmt == LZ4:
                    wire = struct.pack('<I', size) + wire
            limit = size - 1 if key == 'short' else size if key == 'exact' else 200000
            if key == 'short':
                expected = None
            for level in (LEVELS if encode else [None]):
                n = c.c_size_t()
                fn = codec.zc_compress if encode else codec.zc_decompress
                calls += 1
                ptr = fn(fmt, wire, len(wire), level if encode else limit, c.byref(n))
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
        if not calls:
            raise ValueError(f'No codec calls for {key}')
        status = 'fail' if errors else 'pass'
        results.append(dict(id=row['id'], calls=calls, feature=row['id'], status=status,
                            backends={'c99/native': status}, detail='\n'.join(errors) or f"{row['name']} · {calls} codec calls"))
    if cases:
        raise ValueError(f'Unregistered compression fixtures {cases.keys()}')
    execution = (f'Native C99 zip with Python zlib {zlib.ZLIB_RUNTIME_VERSION} and '
                 f'liblz4 {lz4.LZ4_versionString().decode()}. Default encoder setting and levels 0–9. {sum(r["calls"] for r in results):,} codec calls across {len(results)} grouped checks.')
    return results, {'zip': hashlib.sha256(library.read_bytes()).hexdigest()}, execution


def describe(data):
    return 'rejection' if data is None else f'{len(data)} bytes ({hashlib.sha256(data).hexdigest()[:16]})'
