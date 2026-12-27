"""Check the bytes, length, errno and write boundaries of DNS record text."""

import json


def declarations():
    yield '#include <arpa/nameser.h>'
    yield '''
static int record(int separate, int type, int cls, unsigned ttl, const unsigned char *data,
                  int size, const char *context, const char *origin, int capacity,
                  const char *expected, int result, int error) {
    /* The answer owner points to www.test in the question. RDATA names may
       also point to the test label at offset 16. No resolver or network I/O. */
    unsigned char packet[512]={0x52,0x11,0x81,0x80,0,1,0,1,0,0,0,0,
                              3,'w','w','w',4,'t','e','s','t',0,0,1,0,1,0xc0,12};
    ns_put16(type,packet+28);
    ns_put16(cls,packet+30);
    ns_put32(ttl,packet+32);
    ns_put16(size,packet+36);
    memcpy(packet+38,data,size);
    unsigned char saved[512];
    memcpy(saved,packet,sizeof saved);
    ns_msg msg;
    ns_rr rr;
    if(ns_initparse(packet,38+size,&msg) || ns_parserr(&msg,ns_s_an,0,&rr)) return 0;
    char storage[514];
    memset(storage,'!',sizeof storage);
    errno=57;
    int n=separate ? ns_sprintrrf(packet,38+size,"www.test",cls,type,ttl,packet+38,size,
                                  context,origin,storage+1,capacity)
                   : ns_sprintrr(&msg,&rr,context,origin,storage+1,capacity);
    if(n!=result || errno!=error || storage[0]!='!' || memcmp(packet,saved,sizeof packet)) return 0;
    if(expected && memcmp(storage+1,expected,strlen(expected)+1)) return 0;
    for(int i=capacity+1;i<514;i++) if(storage[i]!='!') return 0;
    return 1;
}'''


def cases():
    # The expected strings are explicit. A common owner exercises compression,
    # context suppression and the column layout independently of record type.
    a = 'c0000207'
    address = '1H IN A\t\t192.0.2.7'
    for context, origin, owner in [
        (None, None, 'www.test.\t\t'), ('WWW.TEST.', None, '\t\t\t'),
        ('other.test', 'test.', 'www\t\t\t'), (None, 'TEST', 'www\t\t\t'),
        (None, 'www.test', '@\t\t\t'), (None, '.', 'www.test\t\t'),
        (None, 'est', 'www.test.\t\t'), (None, 'other.test', 'www.test.\t\t'),
    ]:
        yield 1, 1, 3600, a, context, origin, owner + address
    for cls, text in [(3, 'CH'), (4, 'HS'), (254, 'NONE'), (255, 'ANY'), (77, 'CLASS77')]:
        pad = '\t\t' if len(text) == 2 else '\t'
        yield 1, cls, 0, a, None, None, f'www.test.\t\t0S {text} A{pad}192.0.2.7'
    for ttl, text in [(0, '0S'), (60, '1M'), (61, '1m1s'), (86400, '1D'),
                      (604800, '1W'), (694861, '1w1d1h1m1s')]:
        pad = '\t\t' if len(text) == 2 else '\t' if len(text) < 10 else '  '
        yield 1, 1, ttl, a, None, None, f'www.test.\t\t{text} IN A{pad}192.0.2.7'
    soa = ('www @ (\n\t\t\t\t\t1\t\t; serial\n\t\t\t\t\t1H\t\t; refresh\n'
           '\t\t\t\t\t30M\t\t; retry\n\t\t\t\t\t1D\t\t; expiry\n\t\t\t\t\t0S )\t\t; minimum\n')
    for kind, wire, body in [
        (2, 'c00c', 'NS\twww'), (2, '00', 'NS\t.'), (5, '03667470c010', 'CNAME\tftp'),
        (6, 'c00cc0100000000100000e10000007080001518000000000', 'SOA\t' + soa),
        (7, 'c010', 'MB\t@'), (8, 'c00c', 'MG\twww'), (9, 'c00c', 'MR\twww'),
        (12, 'c010', 'PTR\t@'), (13, '03637075026f73', 'HINFO\t"cpu" "os"'),
        (14, 'c00cc010', 'MINFO\twww @'), (15, '000ac00c', 'MX\t10 www'),
        (16, '', 'TXT\t'), (16, '03416243000678223b5c7a20', 'TXT\t"AbC" "" "x\\";\\\\z "'),
        (17, 'c010c00c', 'RP\t@ www'), (18, '0001c00c', 'AFSDB\t1 www'),
        (19, '03313233', 'X25\t"123"'), (20, '01310132', 'ISDN\t"1" "2"'),
        (21, '0002c010', 'RT\t2 @'), (22, '1234abcd', 'NSAP\t0x12.34AB.CD'),
        (26, '0005c010c00c', 'PX\t5 @ www'), (28, '00'*16, 'AAAA\t::'),
        (28, '20010db8000000000000000000000001', 'AAAA\t2001:db8::1'),
        (33, '0001000201bbc00c', 'SRV\t1 2 443 www'),
        (35, '0001000201730000c00c', 'NAPTR\t1 2 "s" "" "" www'),
        (36, '000ac010', 'KX\t10 @'), (39, 'c00c', 'DNAME\twww'),
        (43, '12340802abcd', 'DS\t4660 8 2 ABCD'), (44, '0102abef', 'SSFP\t1 2 ABEF'),
        (11, 'c0000205068001', 'WKS\t192.0.2.5 6 ( \n\t\t\t\t0 15 )'),
        (20, '0131', 'ISDN\t"1" '),
        (25, '01010308010203', 'KEY\t0x0101 3 8 AQID ; key_tag= 0'),
        (30, 'c00c40010008', 'NXT\twww A MX AAAA'),
        (37, '01010308010203', 'CERT\t257 776 1  AgM='),
        (38, '4020010db800000001c00c', 'A\t\t64 ::2001:db8:0:1 www'),
        (41, '', 'OPT\t1 bytes'),
        (45, '0a0102c0000201010203', 'IPSECKEY\t10 1 2 192.0.2.1 AQID'),
        (47, 'c00c000440010008', 'NSEC\twww A MX AAAA'),
        (47, 'c010000140010140', 'NSEC\t@ A TYPE257'),
        (48, '01010308' + '00'*12, 'DNSKEY\t0x0101 3 8 (\n\t\tAAAAAAAAAAAAAAAA ) ; key_tag= 0'),
        (49, '010203', 'DHCID\t AQID'),
        (50, '0101000402abcd050102030405000140', 'NSEC3\t1 1 4 ABCD 04106105 A'),
        (51, '0101000402abcd', 'NSEC3PARAM  1 1 4 ABCD'),
        (55, '03020003abcdef010203c00c', 'HIP\t( 2 ABCDEF\n\t\t\t\t\tAQID\n\t\t\t\t\twww )'),
        (99, '03616263', 'SPF\t"abc"'),
        (250, 'c00c00000000000500020003010203000200070000', 'TSIG\twww 7'),
        (65001, '61626364656667', 'TYPE65001  \\# 7 (\t; unknown RR type\n\t61 62 63 64 65 66 67 )\t\t\t; abcdefg'),
        (1, '', 'A\t\t\\# 0\t; RR format error'),
        (1, '636174', 'A\t\t\\# 3 (\t; RR format error\n\t63 61 74 )\t\t\t\t\t; cat'),
        (65001, '', 'TYPE65001  \\# 0\t; unknown RR type'),
        (65001, '61627f00', 'TYPE65001  \\# 4 (\t; unknown RR type\n\t61 62 7f 00 )\t\t\t\t\t; ab..'),
    ]:
        yield kind, 1, 3600, wire, None, 'test', 'www\t\t\t1H IN ' + body


def checks():
    for separate, name in enumerate(('ns_sprintrr', 'ns_sprintrrf')):
        for kind, cls, ttl, wire, context, origin, expected in cases():
            data = ','.join(map(str, bytes.fromhex(wire))) or '0'
            label = f'type {kind} class {cls} ttl {ttl} data {wire} context {context} origin {origin}'
            ctx = json.dumps(context) if context else 'NULL'
            zone = json.dumps(origin) if origin else 'NULL'
            yield name, label, f'''
                const unsigned char data[]={{{data}}};
                ok=record({separate},{kind},{cls},{ttl},data,{len(wire)//2},{ctx},{zone},
                          512,{json.dumps(expected)},{len(expected)},57);'''
        # Bionic returns the prefix length if only inet_ntop runs out of space.
        for capacity in range(32):
            prefix = 'www.test.\t\t1H IN A\t\t192.0.2.7'
            result = -1 if capacity <= 20 else 20 if capacity < 30 else 29
            error = '57' if capacity in (12, 13) or capacity >= 30 else 'ENOSPC'
            expected = json.dumps(prefix[:result]) if result >= 0 else 'NULL'
            yield name, f'A buffer capacity {capacity}', f'''
                const unsigned char data[]={{192,0,2,7}};
                ok=record({separate},1,1,3600,data,4,NULL,NULL,{capacity},{expected},{result},{error});'''
