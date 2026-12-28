"""Check Bionic priority mask transitions without emitting system log records."""


def declarations():
    yield '#include <sys/syslog.h>'
    yield '#include <syslog.h>'
    yield '#include <limits.h>'
    yield 'static int read_mask(void) { return setlogmask(0); }'


def checks():
    yield 'setlogmask', 'initial mask and repeated query', (
        'errno = EDOM; ok = read_mask() == 255 && setlogmask(0) == 255 && errno == EDOM;')
    priorities = ('EMERG', 'ALERT', 'CRIT', 'ERR', 'WARNING', 'NOTICE', 'INFO', 'DEBUG')
    for number, name in enumerate(priorities):
        yield 'setlogmask', f'{name} alone and through priority', (
            f'errno = ERANGE; ok = setlogmask(LOG_MASK(LOG_{name})) == 255 && '
            f'read_mask() == {1 << number} && setlogmask(LOG_UPTO(LOG_{name})) == {1 << number} && '
            f'read_mask() == {(2 << number) - 1} && setlogmask(255) == {(2 << number) - 1} && '
            'errno == ERANGE;')
    for label, expression, expected in (
            ('disjoint priorities', 'LOG_MASK(LOG_ALERT) | LOG_MASK(LOG_INFO)', '66'),
            ('priority from facility', 'LOG_MASK(LOG_PRI(LOG_MAKEPRI(LOG_LOCAL7, LOG_ERR)))', '8'),
            ('outside priority range', '256', '256'),
            ('mixed high and low bits', '0x40000005', '1073741829'),
            ('sign bit alone', 'INT_MIN', 'INT_MIN'),
            ('all bits set', '-1', '-1')):
        yield 'setlogmask', label, (
            f'int mask = {expression}; errno = EDOM; ok = setlogmask(mask) == 255 && '
            f'read_mask() == {expected} && setlogmask(mask) == {expected} && '
            f'setlogmask(LOG_UPTO(LOG_DEBUG)) == {expected} && read_mask() == 255 && errno == EDOM;')
    yield 'setlogmask', 'restore saved mask after nested change', (
        'int saved = setlogmask(LOG_MASK(LOG_ERR)); int inner = setlogmask(LOG_UPTO(LOG_INFO)); '
        'ok = saved == 255 && inner == 8 && setlogmask(inner) == 127 && read_mask() == 8 && '
        'setlogmask(saved) == 8 && read_mask() == 255;')
