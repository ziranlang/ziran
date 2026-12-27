"""Numeric network address parsing and printing without opening sockets."""


def checks():
    for text, value in [('127.1', 0x7f000001), ('0x10.3.4.8', 0x10030408), ('010.010.010.010', 0x08080808),
                        ('1.2.256', 0x01020100), ('10.1.2.3', 0x0a010203), ('0', 0), ('4294967295', 0xffffffff),
                        ('1..2', None), ('1.2.3.4 ', None), ('256.1.2.3', None), ('08.1.1.1', None)]:
        expected = f'{value if value is not None else 0xffffffff}U'
        yield 'inet_addr', text, f'ok = inet_addr("{text}") == htonl({expected});'
        yield 'inet_network', text, f'ok = inet_network("{text}") == {expected};'
        result = f'== 1 && v.s_addr == htonl({expected})' if value is not None else '== 0'
        yield 'inet_aton', text, f'struct in_addr v; ok = inet_aton("{text}",&v) {result};'
    for net, host, addr in [(10, 0x10203, 0x0a010203), (0xac10, 0xfeff, 0xac10feff),
                            (0xc00002, 0x7b, 0xc000027b)]:
        yield 'inet_makeaddr', f'{net}, {host}', f'struct in_addr v = inet_makeaddr({net},{host}); ok = v.s_addr == htonl({addr}U);'
        for name, value in [('inet_netof', net), ('inet_lnaof', host)]:
            yield name, hex(addr), f'struct in_addr v; v.s_addr = htonl({addr}U); ok = {name}(v) == {value}U;'
    for addr, text in [(0, '0.0.0.0'), (0xc000027b, '192.0.2.123'), (0xffffffff, '255.255.255.255')]:
        yield 'inet_ntoa', text, f'struct in_addr v; v.s_addr = htonl({addr}U); ok = !strcmp(inet_ntoa(v),"{text}");'
    for text, expected, raw in [
            ('010.010.010.010', '10.10.10.10', '0a0a0a0a'), ('192.0.2.1', '192.0.2.1', 'c0000201'),
            ('::', '::', '00'*16), ('::1', '::1', '00'*15+'01'), ('ff01::', 'ff01::', 'ff01'+'00'*14),
            ('2001:DB8:0:0:1:0:0:1', '2001:db8::1:0:0:1', '20010db8000000000001000000000001'),
            ('::ffff:192.0.2.1', '::ffff:192.0.2.1', '00'*10+'ffffc0000201'),
            ('1:2:3:4:5:6:7:8', '1:2:3:4:5:6:7:8', '00010002000300040005000600070008')]:
        data = bytes.fromhex(raw)
        family = 'AF_INET6' if len(data) == 16 else 'AF_INET'
        prefix = 'unsigned char octets[] = {' + ','.join(map(str, data)) + '}; '
        yield 'inet_pton', text, prefix + f'''
            unsigned char buf[17]; memset(buf,33,17);
            ok = inet_pton({family},"{text}",buf) == 1 && !memcmp(buf,octets,{len(data)}) && buf[{len(data)}] == 33;'''
        yield 'inet_ntop', text, prefix + f'''
            char buf[48]; memset(buf,33,48);
            ok = inet_ntop({family},octets,buf,sizeof(buf)) == buf && !strcmp(buf,"{expected}") && buf[{len(expected)+1}] == 33;'''
    for text in ('127.1', '256.1.2.3', '1..2.3', '::1::', '1:2:', '1:2:3:4:5:6:7:8:9', '::ffff:256.0.1.1', '1:gg::'):
        family = 'AF_INET6' if ':' in text else 'AF_INET'
        yield 'inet_pton', 'invalid ' + text, f'''
            unsigned char buf[16]; memset(buf,33,16);
            ok = !inet_pton({family},"{text}",buf) && buf[0] == 33 && buf[15] == 33;'''
    yield 'inet_pton', 'unsupported family', '''
        unsigned char buf[16]; errno = 0; ok = inet_pton(-1,"0.0.0.0",buf) == -1 && errno == EAFNOSUPPORT;'''
    yield 'inet_ntop', 'insufficient space', '''
        char buf[3]; unsigned char bytes[4] = {1,2,3,4}; errno = 0;
        ok = !inet_ntop(AF_INET,bytes,buf,3) && errno == ENOSPC;'''
    for suffix in ('', '_r'):
        for text, expected in [('a:b:c:d:e:f', '0a:0b:0c:0d:0e:0f'), ('0A:00:ff:12:34:56', '0a:00:ff:12:34:56')]:
            octets = ','.join(str(int(x, 16)) for x in text.split(':'))
            prefix = f'unsigned char bytes[] = {{{octets}}}; struct ether_addr addr; '
            target = ',&addr' if suffix else ''
            check = 'p == &addr' if suffix else 'p'
            yield 'ether_aton'+suffix, text, prefix + f'''
                struct ether_addr *p = ether_aton{suffix}("{text}"{target}); ok = {check} && !memcmp(p,bytes,6);'''
            target = ',buf' if suffix else ''
            check = 'p == buf && buf[18] == 33' if suffix else 'p'
            yield 'ether_ntoa'+suffix, expected, prefix + f'''
                char buf[19]; buf[18] = 33; memcpy(&addr,bytes,6);
                char *p = ether_ntoa{suffix}(&addr{target}); ok = {check} && !strcmp(p,"{expected}");'''
        for text in ('a:b:c:d:e', '0a:00:ff:12:34:56x', '00:11:22:33:44:55:66'):
            target = ',&addr' if suffix else ''
            yield 'ether_aton'+suffix, 'invalid ' + text, f'struct ether_addr addr; ok = !ether_aton{suffix}("{text}"{target});'
    for text, expected in [('0x47.0005.80.005A', '0x47.0005.8000.5A'), ('0xab12cd', '0xAB.12CD'),
                           ('0x01.23+45/67', '0x01.2345.67')]:
        data = bytes.fromhex(expected[2:].replace('.', ''))
        prefix = 'unsigned char bytes[] = {' + ','.join(map(str, data)) + '}; '
        yield 'inet_nsap_addr', text, prefix + f'''
            unsigned char out[20]; ok = inet_nsap_addr("{text}",out,20) == {len(data)} && !memcmp(bytes,out,{len(data)});'''
        yield 'inet_nsap_ntoa', expected, prefix + f'''
            char buf[80]; ok = inet_nsap_ntoa({len(data)},bytes,buf) == buf && !strcmp(buf,"{expected}");'''
    for text in ('0xabc', '0x12xx', '00'):
        yield 'inet_nsap_addr', 'invalid ' + text, f'unsigned char out[20]; ok = !inet_nsap_addr("{text}",out,20);'
    yield 'inet_nsap_ntoa', '255-byte ceiling and final terminator', '''
        unsigned char bytes[256] = {0}; char buf[641]; buf[640] = 33;
        ok = inet_nsap_ntoa(256,bytes,buf) == buf && strlen(buf) == 639 && buf[640] == 33;'''
