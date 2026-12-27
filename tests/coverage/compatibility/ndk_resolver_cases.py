"""Bionic DNS validation, symbol tables and resolver diagnostics without a network."""

import json


def declarations():
    # The API 35 ELF exports these interfaces. Their C prototypes live in
    # Bionic's libc/dns/include/resolv_private.h, outside the NDK headers.
    yield '''#include <resolv.h>
#include <time.h>
#ifdef __ANDROID__
struct res_sym { int number; const char *name, *humanname; };
extern const struct res_sym __p_class_syms[], __p_type_syms[];
extern int __res_hnok(const char *), __res_ownok(const char *);
extern int __res_mailok(const char *), __res_dnok(const char *);
extern int __sym_ston(const struct res_sym *, const char *, int *);
extern const char *__sym_ntos(const struct res_sym *, int, int *);
extern const char *__sym_ntop(const struct res_sym *, int, int *);
extern const char *__p_time(uint32_t), *__p_rcode(int), *__p_option(unsigned long);
extern char *__p_secstodate(unsigned long);
#endif
static const struct res_sym custom[] = {
    {42, "ABC", "First"}, {5, "XYZ", "Other"}, {42, "Alias", "Last"}, {-4, NULL, NULL}
};'''


def validation():
    # Host, owner, mailbox and domain syntax have different rules for
    # wildcards, escaped separators and label boundaries.
    vectors = [('', '1111'), ('.', '1111'), ('..', '1111'), ('a', '1101'), ('.a', '1111'),
               ('x..y', '1111'), ('a_b', '1101'), ('_', '0001'), ('_a', '0001'),
               ('a_', '0001'), ('-a', '0001'), ('x-', '0001'), ('a-b', '1101'),
               ('a.-x', '0001'), ('x-.y', '0011'), ('*', '0101'), ('*.', '0111'),
               ('*.example.com', '0111'), ('*a.b', '0011'), ('@.a', '0011'), ('a@b.c', '0011'),
               ('a .b', '0000'), (r'a\ b.c', '0000'), (r'a\.b.c', '0011'), (r'a\.b', '0001'),
               (r'a\\.b', '0011'), ('a.b\\', '0001'), ('192.168.0.1', '1111'), ('a.*.z', '0001'),
               ('a.9', '1111'), ('x.abc.', '1111'), ('*.a_', '0001'), ('x.a_b', '1111')]
    for index, prefix in enumerate(('hn', 'own', 'mail', 'dn')):
        name = '__res_' + prefix + 'ok'
        for sample, expected in vectors:
            text = json.dumps(sample)
            yield name, text, f'ok = {name}({text}) == {expected[index]};'
        for code in (1, 9, 10, 31, 32, 127, 128, 255):
            yield name, f'byte {code} in first label', (
                f'char data[] = {{97, (char){code}, 46, 98, 0}}; ok = !{name}(data);')


def tables():
    for table, entries in [('class', [(0, 1, 'IN', None), (1, 3, 'CH', None), (2, 3, 'CHAOS', None),
                                      (3, 4, 'HS', None), (4, 4, 'HESIOD', None), (5, 255, 'ANY', None),
                                      (6, 254, 'NONE', None), (7, 1, None, None)]),
                           ('type', [(0, 1, 'A', 'address'), (14, 15, 'MX', 'mail exchanger'),
                                     (27, 28, 'AAAA', 'IPv6 address'), (37, 38, 'A', 'IPv6 address (experminental)'),
                                     (40, 42, 'apl', 'apl'), (56, 256, 'ZXFR', 'compressed zone transfer'),
                                     (62, 38, 'A6', 'IPv6 Address'), (66, 255, 'ANY', '"any"'),
                                     (67, 32769, 'DLV', 'DNSSEC look-aside validation'), (68, 0, None, None)])]:
        symbol = '__p_' + table + '_syms'
        for i, number, name, human in entries:
            body = f'const volatile struct res_sym *row = &{symbol}[{i}]; ok = row->number == {number}'
            for key, value in [('name', name), ('humanname', human)]:
                if value is None:
                    body += f' && !row->{key}'
                else:
                    body += f' && row->{key} && !strcmp(row->{key}, {json.dumps(value)})'
            yield symbol, f'entry {i}, {name or "terminator"}', body + ';'
    for key, number in [('ABC', 42), ('abc', 42), ('xYz', 5), ('ALIAS', 42), ('First', -4), ('42', -4), ('', -4)]:
        yield '__sym_ston', f'lookup "{key}"', (
            f'int found = -1; int n = __sym_ston(custom, "{key}", &found); '
            f'ok = n == {number} && found == {int(number != -4)};')
    for suffix, values in [('ntos', {42: 'ABC', 5: 'XYZ'}), ('ntop', {42: 'First', 5: 'Other'})]:
        for n in (42, 5, 0, -1, 2147483647, -2147483648):
            yield '__sym_' + suffix, f'lookup {n}', (
                f'int found = -1; const char *s = __sym_{suffix}(custom, {n}, &found); '
                f'ok = s && !strcmp(s, "{values.get(n, n)}") && found == {int(n in values)};')
    yield '__sym_ntop', 'match without description', (
        'int found = 0; ok = !__sym_ntop(__p_class_syms, 1, &found) && found == 1;')


def checks():
    yield from validation()
    yield from tables()
    codes = dict(enumerate('NOERROR FORMERR SERVFAIL NXDOMAIN NOTIMP REFUSED YXDOMAIN YXRRSET NXRRSET NOTAUTH NOTZONE'.split()))
    codes.update({11: '', 16: 'BADSIG', 17: 'BADKEY', 18: 'BADTIME'})
    for n in (-1, *range(20), 255, 65535):
        yield '__p_rcode', str(n), f'ok = !strcmp(__p_rcode({n}), "{codes.get(n, n)}");'
    options = dict(enumerate(('init debug aaonly(unimpl) usevc primry(unimpl) igntc recurs '
                              'defnam styopn dnsrch insecure1 insecure2 noaliases inet6').split()))
    options.update({20: 'no-tld-query', 21: 'dnssec', 28: 'dname', 30: 'edns0', 31: 'no-nibble2'})
    expected = {1 << bit: value for bit, value in options.items()}
    for mask in (0, 3, *(1 << bit for bit in range(32)), 0xffffffff):
        text = expected.get(mask, f'?0x{mask:x}?')
        yield '__p_option', hex(mask), f'ok = !strcmp(__p_option({mask}UL), "{text}");'
    for value, ttl, date in [(0, '0S', '19700101000000'), (1, '1S', '19700101000001'),
                             (60, '1M', '19700101000100'), (61, '1m1s', '19700101000101'),
                             (3600, '1H', '19700101010000'), (604801, '1w1s', '19700108000001'),
                             (951827696, '1573w5d12h34m56s', '20000229123456'),
                             (2147483647, '3550w5d3h14m7s', '20380119031407'),
                             (2147483648, '3550w5d3h14m8s', '20380119031408'),
                             (4294967295, '7101w3d6h28m15s', '21060207062815')]:
        yield '__p_time', str(value), f'ok = !strcmp(__p_time({value}U), "{ttl}");'
        wrapped = {2147483648: '19011213204552', 4294967295: '19691231235959'}.get(value, date)
        yield '__p_secstodate', f'{value} as time_t', (
            f'ok = !strcmp(__p_secstodate({value}UL), sizeof(time_t) == 4 ? "{wrapped}" : "{date}");')
