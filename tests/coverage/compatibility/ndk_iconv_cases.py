"""Check bytes, pointer movement and remaining capacity against static Android iconv."""


def declarations():
    yield '#include <iconv.h>'
    yield '''static int convert(const char *src, const char *dst, char *data, size_t size,
            size_t capacity, size_t consumed, const char *expected, size_t written,
            size_t result, int error) {
        iconv_t c = iconv_open(dst, src);
        if (c == (iconv_t)-1L) return 0;
        char buf[128]; memset(buf, 90, sizeof buf);
        char *input = data, *output = buf;
        size_t left = size, space = capacity;
        errno = 0;
        size_t count = iconv(c, &input, &left, &output, &space);
        int ok = count == result && (!error || errno == error) && input == data + consumed &&
                 left == size - consumed && output == buf + written && space == capacity - written &&
                 !memcmp(buf, expected, written) && buf[written] == 90;
        return !iconv_close(c) && ok;
    }'''


def literal(data):
    return '"' + ''.join(f'\\x{byte:02x}' for byte in data) + '"'


def conversion(src, dst, data, expected, *, capacity=100, consumed=None, error=None, count=0):
    used = len(data) if consumed is None else consumed
    result = '(size_t)-1' if error else str(count)
    label = f'{src} to {dst}, {data.hex()}, {capacity} bytes'
    return 'iconv', label, (f'ok = convert("{src}", "{dst}", {literal(data)}, {len(data)}, {capacity}, '
                            f'{used}, {literal(expected)}, {len(expected)}, {result}, {error or 0});')


def checks():
    encodings = {'UTF-8': 'utf8', 'UTF-16LE': 'utf-16-le', 'UTF-16BE': 'utf-16-be',
                 'UTF-32LE': 'utf-32-le', 'UTF-32BE': 'utf-32-be', 'WCHAR_T': 'utf-32-le',
                 'US-ASCII': 'ascii'}
    for spelling in (*encodings, 'UTF008', 'ut F-8', 'us_ascii', 'ASCII//TRANSLIT', 'ASCII//IGNORE'):
        yield 'iconv_open', spelling, (f'iconv_t h = iconv_open("{spelling}", "utf8"); '
                                       'ok = h != (iconv_t)-1L && !iconv_close(h);')
    for bad in ('', 'utf16', 'latin1', 'UTF-7', 'UTF8//ignore', 'utf8//other', 'utf32'):
        yield 'iconv_open', f'reject "{bad}"', (f'errno = 0; ok = iconv_open("{bad}", "UTF8") == '
                                                '(iconv_t)-1L && errno == EINVAL;')
    yield 'iconv_open', 'source suffix', ('errno = 0; ok = iconv_open("ASCII", "UTF8//IGNORE") == '
                                           '(iconv_t)-1L && errno == EINVAL;')
    yield 'iconv_close', 'invalid handle', 'errno = 0; ok = iconv_close((iconv_t)-1L) == -1 && errno == EBADF;'
    yield 'iconv_close', 'independent handles', '''
        iconv_t a = iconv_open("ASCII", "UTF8"), b = iconv_open("ASCII", "UTF8");
        ok = a != (iconv_t)-1L && b != (iconv_t)-1L && a != b && !iconv_close(a) && !iconv_close(b);'''
    yield 'iconv', 'reset with absent input', '''
        iconv_t c = iconv_open("UTF8", "UTF8"); char *p = NULL; size_t left = 0;
        ok = c != (iconv_t)-1L && !iconv(c,NULL,NULL,NULL,NULL) && !iconv(c,&p,&left,NULL,NULL) && !iconv_close(c);'''
    yield 'iconv', 'invalid handle', '''
        errno = 0;
        ok = iconv((iconv_t)-1L, NULL, NULL, NULL, NULL) == (size_t)-1 && errno == EBADF;'''
    yield 'iconv', 'resume after a short write at a surrogate pair', r'''
        char input[] = "A\xf0\x9f\x8c\x80Z", buf[11];
        memset(buf, 90, sizeof buf);
        char *src = input, *dst = buf + 1;
        size_t left = 6, space = 5;
        iconv_t c = iconv_open("UTF-16BE", "UTF-8");
        if (c == (iconv_t)-1L) return 2;
        errno = 0;
        ok = iconv(c,&src,&left,&dst,&space) == (size_t)-1 && errno == E2BIG &&
             src == input + 1 && dst == buf + 3 && left == 5 && space == 3 && buf[3] == 90;
        space = 6;
        ok = ok && !iconv(c,&src,&left,&dst,&space) && !left && !space &&
             src == input + 6 && dst == buf + 9 && !memcmp(buf+1,"\x00\x41\xd8\x3c\xdf\x00\x00\x5a",8) &&
             buf[0] == 90 && buf[9] == 90;
        if (iconv_close(c)) return 3;'''
    yield 'iconv', 'resume after an incomplete character', r'''
        char data[] = "A\xe2\x82\xac", buf[5];
        char *src = data, *dst = buf;
        size_t left = 3, space = 4;
        iconv_t c = iconv_open("UTF-8", "UTF-8");
        if (c == (iconv_t)-1L) return 2;
        errno = 0;
        ok = iconv(c,&src,&left,&dst,&space) == (size_t)-1 && errno == EINVAL &&
             src == data+1 && dst == buf+1 && left == 2 && space == 3;
        ++left;
        ok = ok && !iconv(c,&src,&left,&dst,&space) && !space && !left && !memcmp(buf,data,4);
        if (iconv_close(c)) return 3;'''
    for src, codec in encodings.items():
        for dst, target in encodings.items():
            sample = 'Az!\x7f' if 'ascii' in (codec, target) else 'Aá漢🌀\U0010ffff'
            data, expected = sample.encode(codec), sample.encode(target)
            yield conversion(src, dst, data, expected, capacity=len(expected))
            yield conversion(src, dst, data, sample[:-1].encode(target), capacity=len(expected) - 1,
                             consumed=len(sample[:-1].encode(codec)), error='E2BIG')
    for src, data, error in [('UTF8', b'\x80', 'EILSEQ'), ('UTF8', b'\xc0\x80', 'EILSEQ'),
                             ('UTF8', b'\xe2\x82', 'EINVAL'), ('UTF8', b'\xed\xa0\x80', 'EILSEQ'),
                             ('UTF16LE', b'A', 'EINVAL'), ('UTF16BE', b'\xd8\0', 'EINVAL'),
                             ('UTF16LE', b'\0\xdc', 'EILSEQ'), ('UTF32BE', b'\0\0A', 'EINVAL'),
                             ('ASCII', b'\x80', 'EILSEQ')]:
        yield conversion(src, 'UTF8', data, b'', error=error, consumed=0)
    yield conversion('UTF8', 'UTF8', b'', b'', capacity=0)
    yield conversion('UTF8', 'ASCII', 'aá漢z'.encode(), b'a', consumed=1, error='EILSEQ')
    yield conversion('UTF8', 'ASCII//TRANSLIT', 'aá漢z'.encode(), b'a??z', count=2)
    yield conversion('UTF8', 'ASCII//IGNORE', 'aá漢z'.encode(), b'az', error='EILSEQ')
    yield conversion('UTF8', 'UTF16LE', b'\0', b'\0\0', capacity=3, consumed=0, error='E2BIG')
    for suffix in ('LE', 'BE'):
        for width in (16, 32):
            codec = f'utf-{width}-{suffix.lower()}'
            sample = 'A\0Z'
            yield conversion('UTF' + str(width) + suffix, 'UTF8', sample.encode(codec), sample.encode())
    for size in range(5):
        yield conversion('UTF8', 'UTF32BE', '𐀀'.encode(), b'' if size < 4 else b'\x00\x01\x00\x00',
                         capacity=size, consumed=0 if size < 4 else 4, error='E2BIG' if size < 4 else None)
    # Android distinguishes incomplete input from an invalid completed scalar.
    for data in ('c0', 'c1', 'eda0', 'f5', 'f080', 'f4a0', 'f7'):
        yield conversion('UTF8', 'UTF8', bytes.fromhex(data), b'', error='EINVAL', consumed=0)
    for data in ('e261', 'f8', 'ff', 'f5808080', 'f7808080'):
        yield conversion('UTF8', 'UTF8', bytes.fromhex(data), b'', error='EILSEQ', consumed=0)
    # The pinned encoder accepts the entire four-byte range from a wide input.
    for src, data, expected in [('UTF16BE', 'd8000041', 'e29181'), ('UTF16BE', 'dbffdbff', 'f48fafbf'),
                                ('UTF32BE', '0000d800', 'eda080'), ('UTF32BE', '00110000', 'f4908080'),
                                ('UTF32BE', '001fffff', 'f7bfbfbf')]:
        yield conversion(src, 'UTF8', bytes.fromhex(data), bytes.fromhex(expected))
    for data in ('00200000', 'ffffffff'):
        yield conversion('UTF32BE', 'UTF8', bytes.fromhex(data), b'', error='EILSEQ', consumed=0)
