"""Additional Bionic calls with independent byte, wide and pointer checks."""


def checks():
    for prefix, end, mem, unit, lit in [('str', 'stp', 'mem', 'char', ''),
                                        ('wcs', 'wcp', 'wmem', 'wchar_t', 'L')]:
        def write(name, call, result, initial, expected):
            # Compare all eight elements, including padding and canaries.
            return (name, call, f'{unit} d[8] = {lit}"{initial}"; '
                    f'ok = {call} == {result} && !{mem}cmp(d, {lit}"{expected}", 8);')

        for n in (0, 1, 3, 6):
            call = f'{prefix}nlen({lit}"abc", {n})'
            yield prefix + 'nlen', call, f'ok = {call} == {min(n, 3)};'
        for name, args, result, expected in [
                (end + 'cpy', '""', 'd', r'\0BCDEFG'),
                (end + 'cpy', '"abc"', 'd + 3', r'abc\0EFG'),
                (end + 'ncpy', '"abc", 0', 'd', 'ABCDEFG'),
                (end + 'ncpy', '"abc", 2', 'd + 2', 'abCDEFG'),
                (end + 'ncpy', '"abc", 5', 'd + 3', r'abc\0\0FG'),
                (prefix + 'lcpy', '"abc", 0', '3', 'ABCDEFG'),
                (prefix + 'lcpy', '"abc", 1', '3', r'\0BCDEFG'),
                (prefix + 'lcpy', '"abc", 3', '3', r'ab\0DEFG'),
                (prefix + 'lcpy', '"abc", 6', '3', r'abc\0EFG'),
                (mem + 'pcpy', r'"x\0z", 0', 'd', 'ABCDEFG'),
                (mem + 'pcpy', r'"x\0z", 3', 'd + 3', r'x\0zDEFG')]:
            yield write(name, f'{name}(d, {lit}{args})', result, 'ABCDEFG', expected)
        for n, size, text in [(0, 3, r'AB\0DEFG'), (1, 4, r'AB\0DEFG'), (3, 5, r'AB\0DEFG'),
                              (4, 5, r'ABx\0EFG'), (7, 5, r'ABxyz\0G')]:
            name = prefix + 'lcat'
            yield write(name, f'{name}(d, {lit}"xyz", {n})', size, r'AB\0DEFG', text)
        for op, arg, sign in [('casecmp', '"aBc"', '=='), ('casecmp', '"ab"', '>'),
                              ('casecmp', '"aBd"', '<'), ('ncasecmp', '"x", 0', '=='),
                              ('ncasecmp', '"aBd", 2', '=='), ('ncasecmp', '"aBd", 3', '<'),
                              ('ncasecmp', '"aB", 5', '>')]:
            name = prefix + op
            call = f'{name}({lit}"AbC", {lit}{arg})'
            yield name, call, f'ok = {call} {sign} 0;'
        for op, limit, text in [('dup', '', 'abc'), ('dup', '', '')] + (
                [('ndup', ', 0', ''), ('ndup', ', 2', 'ab'), ('ndup', ', 8', 'abc')] if not lit else []):
            name = prefix + op
            source = '' if op == 'dup' and not text else 'abc'
            yield name, f'{name}({lit}"{source}"{limit})', (
                f'{unit} s[4] = {lit}"{source}"; {unit} *p = {name}(s{limit}); '
                f's[0] = 88; ok = p && p != s && !{prefix}cmp(p, {lit}"{text}"); free(p);')

    yield 'wcsdup', 'non-ASCII wide characters and independent storage', """
        wchar_t src[4] = {937, 20013, 128578, 0}; wchar_t *p = wcsdup(src);
        src[1] = 0; ok = p && p[0] == 937 && p[1] == 20013 && p[2] == 128578 && !p[3]; free(p);"""
    yield 'strnlen', 'unterminated input with exact bound', """
        char src[3] = {'a','b','c'}; ok = strnlen(src, 3) == 3;"""
    yield 'wcsnlen', 'unterminated wide input with exact bound', """
        wchar_t src[3] = {937, 20013, 128578}; ok = wcsnlen(src, 3) == 3;"""
    yield 'strndup', 'unterminated input at bound', """
        char src[3] = {'a','b','c'}; char *p = strndup(src, 3);
        ok = p && !memcmp(p, "abc", 4); free(p);"""
    for name, arg, result, expected in [
            ('memccpy', '"abc", 354, 3', 'd + 2', 'abCDEFG'), ('memccpy', '"abc", 120, 3', 'NULL', 'abcDEFG'),
            ('memccpy', '"abc", 97, 0', 'NULL', 'ABCDEFG'), ('memset_explicit', '376, 3', 'd', 'xxxDEFG'),
            ('memset_explicit', '0, 0', 'd', 'ABCDEFG')]:
        call = f'{name}(d, {arg})'
        yield name, call, f'char d[8] = "ABCDEFG"; ok = {call} == {result} && !memcmp(d, "{expected}", 8);'
    for name, args, pos in [
            ('memrchr', '97, 0', 'NULL'), ('memrchr', '353, 6', 's + 4'),
            ('memrchr', '97, 4', 's'), ('memrchr', '120, 6', 'NULL'),
            ('memmem', '6, "", 0', 's'), ('memmem', r'6, "\0a", 2', 's + 3'),
            ('memmem', '2, "aBc", 3', 'NULL'), ('memmem', '6, "ax", 2', 'NULL'),
            ('memmem', '6, "aB", 2', 's'), ('strchrnul', '0', 's + 3'),
            ('strchrnul', '66', 's + 1'), ('strchrnul', '120', 's + 3'),
            ('strcasestr', '""', 's'), ('strcasestr', '"bC"', 's + 1'),
            ('strcasestr', '"cx"', 'NULL')]:
        call = f'{name}(s, {args})'
        yield name, call, r'char s[7] = "aBc\0aB"; ' + f'ok = {call} == {pos};'
    yield 'strsep', 'leading, adjacent and trailing delimiters', '''
        char s[7] = ":a,,b:", *p = s;
        ok = strsep(&p, ":,") == s && !s[0] && p == s + 1 &&
             strsep(&p, ":,") == s + 1 && !strcmp(s + 1, "a") &&
             strsep(&p, ":,") == s + 3 && !s[3] &&
             strsep(&p, ":,") == s + 4 && !strcmp(s + 4, "b") &&
             strsep(&p, ":,") == s + 6 && !p && !strsep(&p, ":,");'''
    yield 'strtok_r', 'interleaved tokens, delimiter changes and exhaustion', '''
        char a[7] = ":a,,b:", b[4] = "x-y", *p = NULL, *q = NULL;
        ok = strtok_r(a, ":,", &p) == a + 1 && !strcmp(a + 1, "a") &&
             strtok_r(b, "-", &q) == b && !strcmp(b, "x") &&
             strtok_r(NULL, ",", &p) == a + 4 && !strcmp(a + 4, "b:") &&
             strtok_r(NULL, "-", &q) == b + 2 && !strcmp(b + 2, "y") &&
             !strtok_r(NULL, ",", &p) && !strtok_r(NULL, "-", &q);'''
    for name in ('ffs', 'ffsl', 'ffsll'):
        for number, bit in [('0', 0), ('-1', 1), ('-40', 4), ('1073741824', 31)] + (
                [('1LL << 51', 52)] if name == 'ffsll' else []):
            call = f'{name}({number})'
            yield name, call, f'ok = {call} == {bit};'
    for value in (-1, 0, 65, 127, 128, 255):
        yield 'isascii', f'isascii({value})', f'ok = !!isascii({value}) == {int(0 <= value < 128)};'
        yield 'toascii', f'toascii({value})', f'ok = toascii({value}) == {value & 127};'
