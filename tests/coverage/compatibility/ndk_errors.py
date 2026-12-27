"""Bionic error strings, including the POSIX and GNU strerror_r ABIs."""

DECLARATIONS = [
    'extern int posix_message(int, char *, size_t) __asm__("strerror_r");',
    'extern char *locale_message(int, locale_t) __asm__("strerror_l");',
    '#define strerror_l locale_message',
    '#define gnu_message strerror_r',
]


def checks():
    for code, symbol, text in [(0, '0', 'Success'), (5, 'EIO', 'I/O error'), (12, 'ENOMEM', 'Out of memory'),
                               (33, 'EDOM', 'Math argument out of domain of func'),
                               (34, 'ERANGE', 'Math result not representable'), (84, 'EILSEQ', 'Illegal byte sequence'),
                               (133, 'EHWPOISON', 'Memory page has hardware error'),
                               (41, None, 'Unknown error 41'), (-1, None, 'Unknown error -1')]:
        for name, suffix in [('strerror', ''), ('strerror_l', ', loc')]:
            yield name, str(code), f'ok = !strcmp({name}({code}{suffix}), "{text}");'
        test = f'name && !strcmp(name, "{symbol}")' if symbol else '!name'
        yield 'strerrorname_np', str(code), f'const char *name = strerrorname_np({code}); ok = {test};'
    for size, expected, result in [(0, 'zzzzzzzz', 'ERANGE'), (1, '', 'ERANGE'),
                                   (5, 'Succ', 'ERANGE'), (8, 'Success', '0')]:
        for name, call, value in [('strerror_r', 'posix_message', result), ('__gnu_strerror_r', 'gnu_message', 'buf')]:
            yield name, f'0, capacity {size}', (f'char buf[10] = "zzzzzzzz"; buf[9] = 33; '
                                               f'ok = {call}(0, buf, {size}) == {value} && '
                                               f'!strcmp(buf, "{expected}") && buf[9] == 33;')
