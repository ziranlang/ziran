"""Bionic documents empty protocol and network databases in <netdb.h>."""


def declarations():
    yield '#include <netdb.h>'
    yield '#include <netinet/in.h>'


def checks():
    # A Linux host may have entries for these. Check both error slots as
    # well as the result. The void cursor controls receive no separate IDs.
    for name, arguments in (
        ('getnetbyname', ('"loopback"', '"default"', '""', '"not-a-network"')),
        ('getnetbyaddr', ('127, AF_INET', '0, AF_INET', '0xffffffffU, AF_INET', '1, AF_INET6', '2, -1')),
        ('getprotobyname', ('"ip"', '"tcp"', '"UDP"', '"icmp"', '""', '"unknown"')),
        ('getprotobynumber', ('0', 'IPPROTO_TCP', 'IPPROTO_UDP', 'IPPROTO_IPV6', '255', '-1', '256')),
    ):
        for value in arguments:
            yield name, value, f'''
                h_errno=TRY_AGAIN; errno=EDOM;
                ok={name}({value})==NULL && errno==EDOM && h_errno==TRY_AGAIN;'''
    for kind in ('net', 'proto'):
        for flag in (0, 1):
            yield f'get{kind}ent', f'repeat and close with stay_open={flag}', f'''
                set{kind}ent({flag}); h_errno=NO_RECOVERY; errno=EINTR;
                ok=get{kind}ent()==NULL && get{kind}ent()==NULL && errno==EINTR && h_errno==NO_RECOVERY;
                end{kind}ent();
                ok=ok && get{kind}ent()==NULL && errno==EINTR && h_errno==NO_RECOVERY;'''
