"""Probe C locale handles and explicit locale arguments against Bionic."""

CLASSES = {
    'alnum': (55, 65, 33), 'alpha': (65, 122, 48), 'blank': (9, 32, 10),
    'cntrl': (0, 127, 32), 'digit': (48, 57, 65), 'graph': (33, 97, 32),
    'lower': (97, 122, 65), 'print': (32, 126, 127), 'punct': (33, 46, 65),
    'space': (10, 32, 97), 'upper': (65, 90, 97), 'xdigit': (70, 57, 103),
}
NUMBERS = {'tol': 'long', 'toul': 'unsigned long', 'toll': 'long long',
           'toull': 'unsigned long long', 'tof': 'float', 'tod': 'double', 'told': 'long double'}


def declarations():
    # Some Bionic headers redirect _l to the non-locale function. Call the
    # specific ABI symbol, and require a matching unresolved reference.
    for op in [*('is' + name for name in CLASSES), 'tolower', 'toupper']:
        yield f'extern int {op}_l(int, locale_t);'
    for prefix, unit in [('str', 'char'), ('wcs', 'wchar_t')]:
        for op, kind in NUMBERS.items():
            name = prefix + op + '_l'
            base = 'int, ' if op.endswith('l') and op != 'told' else ''
            yield f'extern {kind} call_{name}(const {unit} *, {unit} **, {base}locale_t) __asm__("{name}");'
            yield f'#define {name} call_{name}'
    for name, out, src in [('mbsrtowcs_l', 'wchar_t', 'char'), ('wcsrtombs_l', 'char', 'wchar_t')]:
        yield f'extern size_t call_{name}({out} *, const {src} **, size_t, mbstate_t *, locale_t) __asm__("{name}");'
        yield f'#define {name} call_{name}'


def checks():
    yield 'newlocale', 'C locale and invalid name', '''
        locale_t other = newlocale(LC_ALL_MASK, "C", NULL);
        locale_t bad = newlocale(LC_ALL_MASK, "not-a-locale", NULL);
        ok = other && !bad && isalpha_l(65, other);
        if (other) freelocale(other);
        if (bad) freelocale(bad);'''
    yield 'duplocale', 'duplicate remains usable after original is freed', '''
        locale_t original = newlocale(LC_ALL_MASK, "C", NULL);
        if (!original) return 3;
        locale_t copy = duplocale(original);
        freelocale(original);
        ok = copy && tolower_l(65, copy) == 97;
        if (copy) freelocale(copy);'''
    yield 'freelocale', 'release duplicate and reuse original', '''
        locale_t copy = duplocale(loc);
        if (!copy) return 4;
        freelocale(copy);
        ok = isdigit_l(57, loc) && !isdigit_l(65, loc);'''
    yield 'uselocale', 'select, query and restore', '''
        locale_t previous = uselocale(NULL);
        ok = previous && uselocale(loc) == previous && uselocale(NULL) == loc &&
             uselocale(previous) == loc && uselocale(NULL) == previous;'''
    for wide in ('', 'w'):
        for op, (x, y, z) in CLASSES.items():
            name = f'is{wide}{op}_l'
            yield name, f'C locale, {x}, {y}, {z}', (
                f'ok = {name}({x}, loc) && {name}({y}, loc) && !{name}({z}, loc);')
        for op, x, y in [('lower', 65, 97), ('upper', 122, 90)]:
            name = f'to{wide}{op}_l'
            yield name, f'C locale, {x}, {y}, 55', (
                f'ok = {name}({x}, loc) == {y} && {name}({y}, loc) == {y} && {name}(55, loc) == 55;')
    yield 'wctype_l', 'digit and unknown class', '''
        wctype_t cls = wctype_l("digit", loc);
        ok = cls && iswctype(55, cls) && !iswctype(65, cls) && !wctype_l("missing", loc);'''
    yield 'iswctype_l', 'upper with A and a', '''
        wctype_t cls = wctype("upper");
        ok = iswctype_l(65, cls, loc) && !iswctype_l(97, cls, loc);'''
    yield 'wctrans_l', 'tolower on Z and 7', '''
        wctrans_t trans = wctrans_l("tolower", loc);
        ok = trans && towctrans(90, trans) == 122 && towctrans(55, trans) == 55;'''
    yield 'towctrans_l', 'toupper on z and 7', '''
        wctrans_t trans = wctrans("toupper");
        ok = towctrans_l(122, trans, loc) == 90 && towctrans_l(55, trans, loc) == 55;'''
    for prefix, unit, lit in [('str', 'char', ''), ('wcs', 'wchar_t', 'L')]:
        for op, right, limit, relation in [('casecmp', 'ab', '', '=='), ('casecmp', 'ac', '', '<'),
                                           ('ncasecmp', 'ac', ', 1', '=='), ('ncasecmp', 'aa', ', 2', '>'),
                                           ('coll', 'Ab', '', '=='), ('coll', 'ab', '', '<')]:
            name = prefix + op + '_l'
            call = f'{name}({lit}"Ab", {lit}"{right}"{limit}, loc)'
            yield name, call, f'ok = {call} {relation} 0;'
        name = prefix + 'xfrm_l'
        yield name, 'C collation key for Ab', (
            f'{unit} dest[8]; ok = {name}(dest, {lit}"Ab", 8, loc) == 2 && !{prefix}cmp(dest, {lit}"Ab");')
        for op in NUMBERS:
            name = prefix + op + '_l'
            integer = op.endswith('l') and op != 'told'
            for text, value, used in ([(' 0x2a!', 42, 5), ('075!', 61, 3)] if integer else
                                      [('-1.25!', -1.25, 5), ('5e2!', 500, 3)]):
                base = '0, ' if integer else ''
                yield name, f'C locale, "{text}"', (
                    f'{unit} text[] = {lit}"{text}", *end = NULL; '
                    f'ok = {name}(text, &end, {base}loc) == {value} && end == text + {used};')
        name = prefix + 'ftime_l'
        yield name, 'C locale, leap day 2000', (
            f'{unit} buf[16]; struct tm t = {{0}}; t.tm_year = 100; t.tm_mon = 1; t.tm_mday = 29; '
            f'ok = {name}(buf, 16, {lit}"%Y-%m-%d", &t, loc) == 10 && !{prefix}cmp(buf, {lit}"2000-02-29");')
    for name, out, src, lit in [('mbsrtowcs_l', 'wchar_t', 'char', ''), ('wcsrtombs_l', 'char', 'wchar_t', 'L')]:
        yield name, 'C locale, resume at capacity boundary', (
            f'const {src} *s = {lit}"abc"; {out} dest[4]; mbstate_t state = {{0}}; '
            f'ok = {name}(dest, &s, 2, &state, loc) == 2 && s && *s == 99 && '
            f'{name}(dest + 2, &s, 2, &state, loc) == 1 && !s && dest[0] == 97 && '
            'dest[1] == 98 && dest[2] == 99 && !dest[3];')
