"""Bionic locale selection, POSIX language information and column counts."""


def declarations():
    return ['#include <locale.h>', '#include <langinfo.h>', '#include <wchar.h>']


def items():
    yield from [('D_T_FMT', '%F %T %z'), ('D_FMT', '%F'), ('T_FMT', '%T'),
                ('T_FMT_AMPM', '%I:%M:%S %p'), ('AM_STR', 'AM'), ('PM_STR', 'PM')]
    for key, words in [('DAY', 'Sunday Monday Tuesday Wednesday Thursday Friday Saturday'),
                       ('MON', 'January February March April May June July August September October November December')]:
        for index, word in enumerate(words.split(), 1):
            yield f'{key}_{index}', word
            yield f'AB{key}_{index}', word[:3]
    yield from [('RADIXCHAR', '.'), ('YESEXPR', '^[yY]'), ('NOEXPR', '^[nN]')]
    for key in ('ERA', 'ERA_D_FMT', 'ERA_D_T_FMT', 'ERA_T_FMT', 'ALT_DIGITS', 'THOUSEP',
                'CRNCYSTR', '-1', '0', '56'):
        yield key, ''


def checks():
    size = '__ctype_get_mb_cur_max'
    yield size, 'initial encoding', 'ok = MB_CUR_MAX == 4;'
    for name in ('C', 'POSIX', 'C.UTF-8', 'en_US.UTF-8', ''):
        ascii_only = name in ('C', 'POSIX')
        encoding = 'ASCII' if ascii_only else 'UTF-8'
        canonical = 'C' if ascii_only else 'C.UTF-8'
        yield size, f'LC_NUMERIC selects "{name}"', (
            f'char *selected = setlocale(LC_NUMERIC, "{name}"); '
            f'ok = selected && !strcmp(selected, "{canonical}") && MB_CUR_MAX == {1 if ascii_only else 4};')
        yield 'nl_langinfo', f'CODESET in "{name}"', (
            f'ok = setlocale(LC_ALL, "{name}") && !strcmp(nl_langinfo(CODESET), "{encoding}");')
    yield size, 'failed selection leaves encoding intact', '''
        if (!setlocale(LC_ALL, "C")) return 2;
        errno = 0;
        ok = !setlocale(LC_ALL, "C.utf8") && errno == ENOENT && MB_CUR_MAX == 1;
        errno = 0;
        ok = ok && !setlocale(13, "C.UTF-8") && errno == EINVAL && MB_CUR_MAX == 1;'''
    yield size, 'duplicate, change global, select and restore', '''
        if (!setlocale(LC_ALL, "C")) return 2;
        locale_t copy = duplocale(LC_GLOBAL_LOCALE);
        if (!copy || !setlocale(LC_CTYPE, "C.UTF-8")) return 3;
        locale_t saved = uselocale(copy);
        ok = MB_CUR_MAX == 1 && !strcmp(setlocale(LC_ALL, NULL), "C.UTF-8");
        uselocale(saved);
        ok = ok && MB_CUR_MAX == 4;
        freelocale(copy);'''
    for key, value in items():
        yield 'nl_langinfo', key, f'ok = !strcmp(nl_langinfo({key}), "{value}");'
        yield 'nl_langinfo_l', f'{key} with C handle', (
            'locale_t loc = newlocale(LC_ALL_MASK, "C", NULL); if (!loc) return 4; '
            f'ok = !strcmp(nl_langinfo_l({key}, loc), "{value}"); freelocale(loc);')
    yield 'nl_langinfo_l', 'CODESET follows active locale with opposite explicit handle', '''
        locale_t c = newlocale(LC_ALL_MASK, "C", NULL);
        locale_t u = newlocale(LC_ALL_MASK, "C.UTF-8", NULL);
        if (!c || !u || !setlocale(LC_ALL, "C.UTF-8")) return 5;
        ok = !strcmp(nl_langinfo_l(CODESET, c), "UTF-8");
        locale_t saved = uselocale(c);
        ok = ok && !strcmp(nl_langinfo_l(CODESET, u), "ASCII");
        uselocale(saved);
        freelocale(c); freelocale(u);'''
    for code in (0, 1, 9, 31, 32, 65, 126, 127, 128, 160, 0x301, 0x4e00, 0xd800, 0x1f600, 0x110000):
        width = 0 if not code else 1 if 32 <= code <= 126 else -1
        yield 'wcwidth', f'U+{code:04X}', f'ok = wcwidth({code}) == {width};'
    for label, data, n, width in [('empty', '0', 1, 0), ('zero limit', '1', 0, 0),
                                  ('printable', '32,65,126,0', 4, 3), ('early NUL', '65,0,9', 3, 1),
                                  ('before control', '65,9', 1, 1), ('control', '65,9', 2, -1),
                                  ('combining mark', '97,769', 2, -1), ('wide', '65,19968', 2, -1)]:
        yield 'wcswidth', label, f'wchar_t data[] = {{{data}}}; ok = wcswidth(data, {n}) == {width};'
