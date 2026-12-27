"""DNS presentation and Base64 adapters, including capacity and malformed input."""

from base64 import b64encode
import json


def declarations():
    yield '''#include <resolv.h>
#ifdef __ANDROID__
extern const u_char *__p_cdname(const u_char *, const u_char *, FILE *);
extern const u_char *__p_cdnname(const u_char *, const u_char *, int, FILE *);
extern const u_char *__p_fqname(const u_char *, const u_char *, FILE *);
extern const u_char *__p_fqnname(const u_char *, const u_char *, int, char *, int);
#endif
static const unsigned char dns_message[1024] = {
    2,'a','b',0, 1,'C',192,0, 0, 1,'.',0, 192,12, 3,'a','b','c',0, 2,'a','.',0
};'''


def names():
    for start, consumed, label in [(0, 4, 'ab'), (4, 4, 'C.ab'), (8, 1, '.'),
                                   (9, 3, r'\.'), (12, 0, ''), (19, 4, r'a\.')]:
        fqdn = label + '.' if consumed and not label.endswith('.') else label
        init = f'const u_char *src = dns_message + {start}; '
        for symbol, text in [('__p_cdname', label), ('__p_cdnname', label), ('__p_fqname', fqdn)]:
            for truncated in ([False, True] if symbol == '__p_cdnname' and consumed > 1 else [False]):
                size = start + 1 if truncated else 23
                extra = f'{size}, ' if symbol == '__p_cdnname' else ''
                data = '' if truncated else text
                end = f'src + {consumed}' if data else 'NULL'
                yield symbol, f'offset {start}, limit {size}' if extra else f'offset {start}', init + f'''
                    FILE *f = tmpfile(); if (!f) return 20;
                    const u_char *end = {symbol}(src, dns_message, {extra}f);
                    rewind(f); char data[16]; size_t n = fread(data, 1, sizeof data, f);
                    ok = end == {end} && n == {len(data)} && !memcmp(data, {json.dumps(data)}, n);
                    if (fclose(f)) return 21;'''
        for size in sorted({1, len(fqdn), len(fqdn) + 1, 16} - {0}):
            success = consumed and size > len(fqdn)
            result = f'end == src + {consumed} && !strcmp(buf, {json.dumps(fqdn)})' if success else '!end'
            yield '__p_fqnname', f'offset {start}, capacity {size}', init + (
                f'char buf[17]; memset(buf, 33, sizeof buf); '
                f'const u_char *end = __p_fqnname(src, dns_message, 23, buf, {size}); '
                f'ok = buf[{size}] == 33 && {result};')


def checks():
    yield from names()
    for data in [b'foobar'[:i] for i in range(7)] + [b'\xfb\xff', b'\0\0\0', bytes(range(32))]:
        encoded = b64encode(data).decode('ascii')
        values = ','.join(map(str, data)) or '0'
        for size in sorted({0, len(encoded) // 2, len(encoded), len(encoded) + 1, len(encoded) + 2}):
            written = min(size // 4 * 4, len(encoded))
            result = len(encoded) if size > len(encoded) else -1
            yield '__b64_ntop', f'{data.hex()} capacity {size}', (
                f'u_char src[] = {{{values}}}; char out[64]; memset(out, 33, sizeof out); '
                f'int n = b64_ntop(src, {len(data)}, out, {size}); '
                f'ok = n == {result} && !memcmp(out, "{encoded}", {written}) && out[{size}] == 33 '
                f'&& out[{written}] == {0 if result >= 0 else 33};')
        for size in sorted({0, len(data) // 2, len(data), len(data) + 1}):
            result = len(data) if size >= len(data) else -1
            yield '__b64_pton', f'"{encoded}" capacity {size}', (
                f'u_char expected[] = {{{values}}}, out[64]; memset(out, 33, sizeof out); '
                f'int n = b64_pton("{encoded}", out, {size}); '
                f'ok = n == {result} && !memcmp(out, expected, {min(len(data), size)}) && out[{size}] == 33;')
    for text in ('Zg', 'Zh==', 'Zm9=', 'Zg=', 'Zg===', 'Zg==A', '==', 'A===', 'A', '--__', '!!!!', 'Zg=X'):
        yield '__b64_pton', f'reject {text}', (
            f'u_char out[9]; memset(out, 33, sizeof out); ok = b64_pton("{text}", out, 8) == -1 && out[8] == 33;')
    for text in ('Zg= =', 'Z g = = ', '\r\tZg==\n'):
        yield '__b64_pton', 'whitespace ' + json.dumps(text), (
            f'u_char out[3] = {{33,33,33}}; ok = b64_pton({json.dumps(text)}, out, 2) == 1 '
            '&& out[0] == 102 && !out[1] && out[2] == 33;')
