"""Check Bionic signal descriptions, real-time bounds and resolver mnemonics."""

SIGNALS = (
    ('HUP', 'Hangup'), ('INT', 'Interrupt'), ('QUIT', 'Quit'), ('ILL', 'Illegal instruction'),
    ('TRAP', 'Trap'), ('ABRT', 'Aborted'), ('BUS', 'Bus error'), ('FPE', 'Floating point exception'),
    ('KILL', 'Killed'), ('USR1', 'User signal 1'), ('SEGV', 'Segmentation fault'),
    ('USR2', 'User signal 2'), ('PIPE', 'Broken pipe'), ('ALRM', 'Alarm clock'),
    ('TERM', 'Terminated'), ('STKFLT', 'Stack fault'), ('CHLD', 'Child exited'),
    ('CONT', 'Continue'), ('STOP', 'Stopped (signal)'), ('TSTP', 'Stopped'),
    ('TTIN', 'Stopped (tty input)'), ('TTOU', 'Stopped (tty output)'),
    ('URG', 'Urgent I/O condition'), ('XCPU', 'CPU time limit exceeded'),
    ('XFSZ', 'File size limit exceeded'), ('VTALRM', 'Virtual timer expired'),
    ('PROF', 'Profiling timer expired'), ('WINCH', 'Window size changed'),
    ('IO', 'I/O possible'), ('PWR', 'Power failure'), ('SYS', 'Bad system call'),
)


def declarations():
    return ['#include <signal.h>', '#include <resolv.h>']


def checks():
    yield '__libc_current_sigrtmin', 'first application signal', 'ok = SIGRTMIN == 42;'
    yield '__libc_current_sigrtmax', 'last application signal', 'ok = SIGRTMAX == 64;'
    for i, (abbr, text) in enumerate(SIGNALS, 1):
        for symbol, value in [('sys_signame', abbr), ('sys_siglist', text)]:
            yield symbol, f'SIG{abbr}', f'ok = SIG{abbr} == {i} && !strcmp({symbol}[SIG{abbr}], "{value}");'
        # strsignal's range ends before the final named entry in sys_siglist.
        if i < 31:
            yield 'strsignal', f'SIG{abbr}', f'ok = !strcmp(strsignal(SIG{abbr}), "{text}");'
    for i in (0, 32, 41, 42, 64):
        for symbol in ('sys_signame', 'sys_siglist'):
            yield symbol, f'unassigned {i}', f'ok = {symbol}[{i}] == NULL;'
    for i in (-2147483648, -1, 0, 31, 32, 41, 42, 43, 52, 64, 65, 2147483647):
        text = f'Real-time signal {i - 42}' if 42 <= i <= 64 else f'Unknown signal {i}'
        yield 'strsignal', str(i), f'ok = !strcmp(strsignal({i}), "{text}");'
    types = dict(enumerate(('A NS MD MF CNAME SOA MB MG MR NULL WKS PTR HINFO MINFO MX TXT RP '
                            'AFSDB X25 ISDN RT NSAP NSAP_PTR SIG KEY PX GPOS AAAA LOC NXT EID '
                            'NIMLOC SRV ATMA NAPTR KX CERT A DNAME SINK OPT apl DS SSFP IPSECKEY '
                            'RRSIG NSEC DNSKEY DHCID NSEC3 NSEC3PARAM').split(), 1))
    types.update({55: 'HIP', 99: 'SPF', 249: 'TKEY', 250: 'TSIG', 251: 'IXFR', 252: 'AXFR',
                  253: 'MAILB', 254: 'MAILA', 255: 'ANY', 256: 'ZXFR', 32769: 'DLV'})
    classes = {1: 'IN', 3: 'CH', 4: 'HS', 254: 'NONE', 255: 'ANY'}
    for kind, names in [('type', types), ('class', classes)]:
        for n in sorted(names.keys() | {-1, 0, 2, 52, 54, 56, 98, 100, 248, 257, 32768, 65535, 65536}):
            numeric = kind.upper() + str(n) if 0 <= n <= 65535 else 'BAD' + kind.upper()
            yield '__p_' + kind, str(n), f'ok = !strcmp(p_{kind}({n}), "{names.get(n, numeric)}");'
