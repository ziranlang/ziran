"""Bionic DNS message diagnostics on a supplied stream and standard output."""

import struct

SUITES = ()
LIBRARIES = {}
MODULE_INPUTS = ('modules/time/tzif.h', 'modules/time/zone.h', 'modules/time/gregorian.h')


def heading(op='QUERY', status='NOERROR', flags=' qr rd ra', counts=(0, 0, 0, 0)):
    names = ('ZONE', 'PREREQUISITE', 'UPDATE') if op == 'UPDATE' else ('QUERY', 'ANSWER', 'AUTHORITY')
    summary = ', '.join(f'{key}: {n}' for key, n in zip((*names, 'ADDITIONAL'), counts, strict=True))
    return f';; ->>HEADER<<- opcode: {op}, status: {status}, id: 4660\n;; flags:{flags}; {summary}\n'


def packet(flags=0x8180, counts=(0, 0, 0, 0)):
    return struct.pack('!6H', 4660, flags, *counts)


def cases():
    error = ';; ns_initparse: Message too long\n'
    name = '__fp_nquery'
    opcodes = ('QUERY', 'IQUERY', 'CQUERYM', 'CQUERYU', 'NOTIFY', 'UPDATE',
               '6', '7', '8', '9', '10', '11', '12', '13', 'ZONEINIT', 'ZONEREF')
    for index, status in enumerate(('NOERROR', 'FORMERR', 'SERVFAIL', 'NXDOMAIN', 'NOTIMP', 'REFUSED',
                                    'YXDOMAIN', 'YXRRSET', 'NXRRSET', 'NOTAUTH', 'NOTZONE', '',
                                    '12', '13', '14', '15')):
        yield name, f'opcode and status {index}', packet(index * 0x801), heading(opcodes[index], status, '') + '\n', 'ENODEV'
    q = b'\x03www\x03com\0\0\x01\0\x01'
    question = ';;\twww.com, type = A, class = IN\n'
    a = bytes.fromhex('c00c00010001000002000004c0000205')
    answer = 'www.com.\t\t8m32s IN A\t192.0.2.5\n'
    for counts in ((1, 0, 0, 0), (1, 1, 0, 0), (1, 2, 0, 0), (1, 1, 1, 1)):
        n = sum(counts) - 1
        yield name, f'sections {counts}', packet(counts=counts) + q + a*n, (
            heading(counts=counts) + question + answer*n), 'ENODEV'
    pair = (2, 0, 0, 0)
    yield name, 'all flags and numeric question', packet(0x87f0, pair) + q + bytes.fromhex('007b007b01'), (
        heading(flags=' qr aa tc rd ra ?? ad cd', counts=pair) + question +
        ';;\t., type = TYPE31488, class = CLASS31489\n'), 'ENODEV'
    for option, line in [('', ''), ('00030000', '; NSID: ; NSID\n'),
                         ('0003000461626378', '; NSID: ; NSID: 61 62 63 78  (abcx)\n'),
                         ('00080004610163ff', '; OPT=8: 61 01 63 ff  (a.c.)\n')]:
        data = bytes.fromhex(option)
        counts = (0, 0, 0, 1)
        body = struct.pack('!BHHIH', 0, 41, 512, 0x01030bdd, len(data)) + data
        yield name, 'EDNS ' + (option or 'no options'), packet(counts=counts) + body, (
            heading(counts=counts) + '; EDNS: version: 3, udp=512, flags=0bdd\n' + line), 'ENODEV'
    one = (1, 0, 0, 0)
    yield name, 'cyclic question', packet(counts=one) + bytes.fromhex('c00c00010001'), (
        heading(counts=one) + ';; ns_parserr: Message too long\n'), 'ENODEV'
    message = packet(counts=(1, 1, 0, 0)) + q + a
    for length in (0, 1, 11, 12, 15, 23, 24, 25, 26, 27, 36, 37, 40, 42):
        yield name, f'packet length {length}', (message + b'\0')[:length], error, 'EMSGSIZE'
    # Exactly 512 bytes, including the two length bytes in TXT data.
    text = b'\xf4' + b'a'*244 + b'\xf3' + b'b'*243
    counts = (0, 1, 0, 0)
    full = packet(counts=counts) + struct.pack('!BHHIH', 0, 16, 1, 0, len(text)) + text
    expected = heading(counts=counts) + '.\t\t\t0S IN TXT\t"' + 'a'*244 + '" "' + 'b'*243 + '"\n'
    for name in ('__fp_nquery', '__fp_query', '__p_query'):
        yield name, 'full TXT packet', full, expected, 'ENODEV'
        yield name, 'padded answer', message.ljust(512, b'\0'), error, 'EMSGSIZE'
        yield name, 'impossible record count', b'\xff'*512, error, 'EMSGSIZE'


def groups():
    result = {}
    for name, label, *_ in cases():
        result.setdefault(name, []).append(label)
    return result


def program():
    lines = [r'''#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <resolv.h>
#ifdef __ANDROID__
extern void __fp_nquery(const unsigned char *, int, FILE *);
extern void __fp_query(const unsigned char *, FILE *);
extern void __p_query(const unsigned char *);
#endif
static int print_packet(int fn, const unsigned char *packet, int size, int error) {
    unsigned char saved[512];
    memcpy(saved,packet,sizeof saved);
    FILE *stream=fn==2 ? stdout : tmpfile();
    if(!stream) return 0;
    errno=77;
    if(fn==0) __fp_nquery(packet,size,stream);
    if(fn==1) __fp_query(packet,stream);
    if(fn==2) __p_query(packet);
    int ok=errno==error && !memcmp(packet,saved,sizeof saved) && !ferror(stream);
    if(fflush(stream)) ok=0;
    if(fn!=2) {
        rewind(stream);
        char buf[1024];
        size_t n=fread(buf,1,sizeof buf,stream);
        if(!feof(stream) || ferror(stream) || fwrite(buf,1,n,stdout)!=n) ok=0;
        if(fclose(stream)) ok=0;
    }
    return ok;
}
int main(void) {''']
    for name, _, data, _, error in cases():
        fn = ('__fp_nquery', '__fp_query', '__p_query').index(name)
        wire = ','.join(map(str, data.rstrip(b'\0'))) or '0'
        lines.append(f'  {{ unsigned char packet[512]={{{wire}}}; '
                     f'int ok=print_packet({fn},packet,{len(data)},{error}); '
                     f'printf("|{name} %d\\n",ok); }}')
    return '\n'.join([*lines, '  return 0;', '}', ''])


def parse(text):
    results = {}
    for name, _, _, expected, _ in cases():
        output, marker, text = text.partition('|' + name + ' ')
        if not marker or text[:2] not in ('0\n', '1\n'):
            raise ValueError(f'Missing DNS output marker for {name}')
        results.setdefault(name, []).append(int(output == expected and text[0] == '1'))
        text = text[2:]
    if text:
        raise ValueError('Unexpected trailing DNS output')
    return results
