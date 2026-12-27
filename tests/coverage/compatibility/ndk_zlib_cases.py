"""Checksum and RFC 1950 one-shot API postconditions for the Android NDK."""

import zlib


def declarations():
    yield '#include <zlib.h>'
    yield """#if defined(__ANDROID__) && !defined(Z_LARGE64)
        extern uLong adler32_combine64(uLong,uLong,z_off64_t);
        extern uLong crc32_combine64(uLong,uLong,z_off64_t);
    #endif"""
    yield '''static void make_data(Bytef *data, unsigned n) {
        for (unsigned i=0; i<n; ++i) data[i]=(Bytef)(i*73+(i>>3)+17);
    }'''


def checksums():
    data = bytes((i*73 + (i >> 3) + 17) & 255 for i in range(5591))
    for base, initial, checksum in [('adler32', 1, zlib.adler32), ('crc32', 0, zlib.crc32)]:
        for op in (base, base + '_z'):
            yield op, 'initialize with null', f'ok={op}(123,Z_NULL,0)=={initial};'
            yield op, 'empty with seed', f'ok={op}(123,(const Bytef *)"",0)==123;'
            for size in (1, 9, 16, 33, 5552, 5591):
                expected = checksum(data[:size], 0x13579bdf)
                yield op, f'seeded binary length {size}', f'''
                    Bytef data[{size}]; make_data(data,sizeof data);
                    ok={op}(0x13579bdfUL,data,sizeof data)=={expected}UL;'''
            yield op, 'incremental split', f'''
                Bytef data[129]; make_data(data,sizeof data);
                uLong first={op}({initial},data,23);
                ok={op}(first,data+23,106)=={checksum(data[:129])}UL;'''
        for op in (base + '_combine', base + '_combine64'):
            for split in (0, 1, 21, 5551, len(data)):
                left, right = checksum(data[:split]), checksum(data[split:])
                yield op, f'combine split at {split}', (
                    f'ok={op}({left}UL,{right}UL,{len(data)-split})=={checksum(data)}UL;')
            if base == 'adler32':
                yield op, 'negative length', f'ok={op}(1,1,-1)==0xffffffffUL;'
        # 2**32-1 zero bytes leave a CRC unchanged. For Adler, only the
        # length modulo 65521 is needed to sum the run of zero bytes.
        length = 2**32 + 37
        if base == 'crc32':
            right = checksum(bytes(38))
            total = checksum(b'abc' + bytes(38))
        else:
            right = checksum(bytes(length % 65521))
            total = checksum(b'abc' + bytes(length % 65521))
        # The NDK headers and static archives use a 32-bit z_off64_t on LP32.
        short_right = checksum(bytes(37))
        short_total = checksum(b'abc' + bytes(37))
        yield base + '_combine64', 'zero run at native offset width', f'''
            z_off64_t length=(z_off64_t){length}LL;
            uLong right=sizeof(length)==8 ? {right}UL : {short_right}UL;
            uLong expected=sizeof(length)==8 ? {total}UL : {short_total}UL;
            ok={base}_combine64({checksum(b'abc')}UL,right,length)==expected;'''
    yield 'get_crc_table', 'all reflected polynomial entries', '''
        const z_crc_t *table=get_crc_table(); ok=table!=Z_NULL;
        for (unsigned i=0;ok && i<256;++i) {
            unsigned v=i;
            for (int j=0;j<8;++j) v=(v>>1)^((v&1)?0xedb88320u:0);
            ok=table[i]==v;
        }'''
    yield 'get_crc_table', 'stable address', 'const z_crc_t *p=get_crc_table(); ok=p && get_crc_table()==p;'


def encode():
    for n in (0, 1, 4095, 4096, 16384, 33554432, 123456789):
        expected = n + (n >> 12) + (n >> 14) + (n >> 25) + 13
        expected += expected >> 7  # Additional allowance in the NDK archive.
        yield 'compressBound', f'length {n}', f'ok=compressBound({n}UL)=={expected}UL;'
    for op in ('compress', 'compress2'):
        for level in ([-1] if op == 'compress' else [-1, 0, 1, 6, 9]):
            arg = '' if op == 'compress' else f',{level}'
            for n in (0, 9, 513):
                yield op, f'level {level}, length {n}', f'''
                    Bytef data[514],packed[560],out[514]; make_data(data,sizeof data);
                    uLongf size=compressBound({n}), len=sizeof out; packed[size]=93; out[{n}]=87;
                    ok={op}(packed,&size,data,{n}{arg})==Z_OK && size<=compressBound({n}) &&
                       packed[compressBound({n})]==93 && uncompress(out,&len,packed,size)==Z_OK &&
                       len=={n} && out[{n}]==87 && !memcmp(out,data,len);'''
        arg = '' if op == 'compress' else ',6'
        for capacity in (0, 1, 4):
            yield op, f'insufficient capacity {capacity}', f'''
                Bytef out[8]; memset(out,89,sizeof out); uLongf n={capacity};
                ok={op}(out,&n,(const Bytef *)"abcdef",6{arg})==Z_BUF_ERROR &&
                   n=={capacity} && out[n]==89;'''
    for level in (-2, 10):
        yield 'compress2', f'invalid level {level}', f'''
            Bytef out[32]={{99}}; uLongf n=sizeof out;
            ok=compress2(out,&n,(const Bytef *)"abc",3,{level})==Z_STREAM_ERROR && !n && out[0]==99;'''


def decode():
    # Keep actual compressed bytes fixed across host zlib revisions.
    fixed = '789c33343236313533b7b00400091e01de'
    for op in ('uncompress', 'uncompress2'):
        for label, encoded, cap, status, plain, consumed in [
            ('empty', '789c030000000001', 0, 'Z_OK', b'', 8),
            ('stored', '7801010900f6ff313233343536373839091e01de', 9, 'Z_OK', b'123456789', 20),
            ('exact fit', fixed, 9, 'Z_OK', b'123456789', 17),
            ('binary match', '789c7364f86f6864ec082601186803ad', 18, 'Z_OK', b'A\0\xff123'*2, 16),
            ('trailing data', fixed+'cafe', 11, 'Z_OK', b'123456789', 17),
            ('short output', fixed, 4, 'Z_BUF_ERROR', b'1234', 8),
            ('invalid header', '00'+fixed[2:], 10, 'Z_DATA_ERROR', b'', 2),
            ('checksum mismatch', fixed[:-2]+'df', 10, 'Z_DATA_ERROR', b'123456789', 17),
            ('truncated trailer', fixed[:-4], 10, 'Z_DATA_ERROR', b'123456789', 15),
        ]:
            src = ','.join(map(str, bytes.fromhex(encoded)))
            expected = ','.join(map(str, plain)) or '0'
            length = '&len' if op == 'uncompress2' else 'len'
            check = f' && len=={consumed}' if op == 'uncompress2' else ''
            yield op, label, f'''
                const Bytef src[]={{{src}}}, expected[]={{{expected}}}; Bytef out[20];
                memset(out,87,sizeof out); uLongf n={cap}; uLong len=sizeof src;
                ok={op}(out,&n,src,{length})=={status} && n=={len(plain)} &&
                   !memcmp(out,expected,n) && out[{cap}]==87{check};'''

        dynamic = bytes.fromhex("789cedc13101000000c2a0aceb5fc2cb16400100000000000000000000000000"
                                "000000000000000000000000000000000000000000000000003753d137b6")
        arg = "&len" if op == "uncompress2" else "len"
        yield op, "dynamic codes across 32 KiB window", f"""
            const Bytef src[]={{{",".join(map(str, dynamic))}}}; Bytef out[40001]; out[40000]=88;
            uLongf n=40000; uLong len=sizeof src;
            ok={op}(out,&n,src,{arg})==Z_OK && n==40000 && len==sizeof src && out[40000]==88;
            for (unsigned i=0;ok && i<n;i++) ok=out[i]==97;"""


def checks():
    yield from checksums()
    yield from encode()
    yield from decode()
    for code, text in [(2, 'need dictionary'), (1, 'stream end'), (0, ''), (-1, 'file error'),
                       (-2, 'stream error'), (-3, 'data error'), (-4, 'insufficient memory'),
                       (-5, 'buffer error'), (-6, 'incompatible version')]:
        yield 'zError', f'status {code}', f'ok=!strcmp(zError({code}),"{text}");'
