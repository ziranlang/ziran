"""Deterministic Bionic stream, formatted I/O and UTC postconditions."""

HEADERS = ['#include <stddef.h>', '#include <stdarg.h>', '#include <time.h>', '#include <locale.h>']

# Each variadic adapter forwards a real va_list and returns the measured count.
# Buffer sizes, output text and argument assignments are checked independently.
WRAPPERS = []
CHECKS = {}


def check(name, label, body, stream=False):
    if stream:
        body = ('FILE *f = tmpfile(); if (!f) return 2; ' + body +
                ' if (fclose(f) != 0) return 3;')
    checks = CHECKS.setdefault(name, {})
    if label in checks:
        raise ValueError(f'Duplicate {name} case: {label}')
    checks[label] = f'  {{ int ok = 0; {body} emit(ok); }}'


def formatted():
    for name, dest, kind, params in [
        ('sprintf', 'out', 'char', 'char *out'),
        ('snprintf', 'out, size', 'char', 'char *out, size_t size'),
        ('swprintf', 'out, size', 'wchar_t', 'wchar_t *out, size_t size'),
        ('sscanf', 'src', 'char', 'const char *src'),
        ('swscanf', 'src', 'wchar_t', 'const wchar_t *src'),
        ('fprintf', 'f', 'char', 'FILE *f'),
        ('fwprintf', 'f', 'wchar_t', 'FILE *f'),
        ('fscanf', 'f', 'char', 'FILE *f'),
        ('fwscanf', 'f', 'wchar_t', 'FILE *f'),
    ]:
        wide = kind == 'wchar_t'
        lit = 'L' if wide else ''
        cmp = 'wcscmp' if wide else 'strcmp'
        stream = dest == 'f'
        get = 'fgetws' if wide else 'fgets'
        put = 'fputws' if wide else 'fputs'
        WRAPPERS.append(f'static int call_v{name}({params}, const {kind} *fmt, ...) {{ '
                        f'va_list ap; va_start(ap, fmt); int n = v{name}({dest}, fmt, ap); '
                        'va_end(ap); return n; }')
        for symbol, call in [(name, name), ('v' + name, 'call_v' + name)]:
            if name.endswith('scanf'):
                source = f'{lit}"4294967295:-37:1234"'
                setup = f'if ({put}({source}, f) < 0) return 4; rewind(f); ' if stream else ''
                args = f'{"f" if stream else source}, {lit}"%zu:%zd:%*2zu%zu", &a, &b, &c'
                check(symbol, 'size conversions with suppression and width',
                      f'{setup}size_t a = 0, c = 0; ptrdiff_t b = 0; int n = {call}({args}); '
                      'ok = n == 3 && a == 4294967295u && b == -37 && c == 34;', stream)
                for text, count, decimal, hexa in [('-37:Af', 2, -37, 175), ('8:q', 1, 8, 99), ('x:1', 0, 17, 99)]:
                    source = f'{lit}"{text}"'
                    setup = f'if ({put}({source}, f) < 0) return 4; rewind(f); ' if stream else ''
                    args = f'{"f" if stream else source}, {lit}"%d:%x", &d, &x'
                    check(symbol, f'"%d:%x" on "{text}"',
                          f'{setup}int d = 17; unsigned x = 99; int n = {call}({args}); '
                          f'ok = n == {count} && d == {decimal} && x == {hexa};', stream)
            else:
                for number, text in [(-37, '-037:af'), (8, '0008:af')]:
                    args = f'{dest.replace("size", "16")}, {lit}"%04d:%x", {number}, 175u'
                    read = f'rewind(f); if (!{get}(out, 16, f)) return 5; ' if stream else ''
                    check(symbol, f'"%04d:%x", {number}, 175u',
                          f'{kind} out[16] = {{0}}; int n = {call}({args}); {read}'
                          f'ok = n == 7 && {cmp}(out, {lit}"{text}") == 0;', stream)
                if name == 'snprintf':
                    for size, expected in [(0, '123456'), (1, ''), (4, 'abc')]:
                        check(symbol, f'capacity {size}, "abcdef"',
                              f'char out[8] = "123456"; int n = {call}(out, {size}, "%s", "abcdef"); '
                              f'ok = n == 6 && strcmp(out, "{expected}") == 0 && out[{size}] == {49 + size};')


def streams():
    for code in (0, 65, 255):
        write = f'if (fputc({code}, f) != {code}) return 6; '
        read = f'ok = fgetc(f) == {code};'
        for name in ('fputc', 'putc'):
            check(name, f'write and read {code}', write.replace('fputc', name) + 'rewind(f); ' + read, True)
        for name in ('fgetc', 'getc'):
            check(name, f'read {code} then EOF', write + 'rewind(f); ' +
                  f'ok = {name}(f) == {code} && {name}(f) == EOF;', True)
        check('ungetc', f'push {code} before 66', 'fputc(66, f); rewind(f); '
              f'ok = ungetc({code}, f) == {code} && fgetc(f) == {code} && fgetc(f) == 66;', True)
    for code in (65, 90):
        for name in ('fputwc', 'putwc', 'fgetwc', 'getwc'):
            put = name if 'put' in name else 'fputwc'
            get = name if 'get' in name else 'fgetwc'
            check(name, f'wide character {code}', f'int w = {put}({code}, f); rewind(f); '
                  f'ok = w == {code} && {get}(f) == {code} && {get}(f) == WEOF;', True)
        check('ungetwc', f'push wide {code} before 66', 'fputwc(66, f); rewind(f); '
              f'ok = ungetwc({code}, f) == {code} && fgetwc(f) == {code} && fgetwc(f) == 66;', True)
    for name in ('fgets', 'fputs', 'fgetws', 'fputws'):
        wide = 'w' in name
        kind, lit, put, get, cmp = (('wchar_t', 'L', 'fputws', 'fgetws', 'wcscmp') if wide else
                                    ('char', '', 'fputs', 'fgets', 'strcmp'))
        for size, expected in [(3, 'ab'), (8, 'abc\\n')]:
            check(name, f'line break after abc, capacity {size}',
                  f'{kind} out[8] = {{0}}; int n = {put}({lit}"abc\\ndef", f); rewind(f); '
                  f'ok = n >= 0 && {get}(out, {size}, f) == out && {cmp}(out, {lit}"{expected}") == 0;', True)
    for name in ('fread', 'fwrite', 'tmpfile', 'fflush', 'rewind', 'ftell'):
        for count in (1, 3):
            check(name, f'{count} binary pairs including NUL',
                  f'char data[6] = {{65,0,66,67,0,68}}; char out[6] = {{0}}; '
                  f'size_t n = fwrite(data, 2, {count}, f); int status = fflush(f); long pos = ftell(f); '
                  f'rewind(f); ok = n == {count} && !status && pos == {2 * count} && ftell(f) == 0 && '
                  f'fread(out, 2, 3, f) == {count} && !memcmp(data, out, {2 * count});', True)
    for name in ('fgetpos', 'fsetpos', 'fseek'):
        for index in (0, 2):
            check(name, f'restore offset {index} in abc', 'fpos_t saved; fputs("abc", f); '
                  f'ok = !fseek(f, {index}, SEEK_SET) && !fgetpos(f, &saved) && fgetc(f) == {97 + index} && '
                  f'!fsetpos(f, &saved) && fgetc(f) == {97 + index};', True)
    for name in ('feof', 'clearerr', 'ferror'):
        check(name, 'empty stream before and after clearing EOF',
              'int before = !feof(f) && !ferror(f); int end = fgetc(f) == EOF && feof(f) && !ferror(f); '
              'clearerr(f); ok = before && end && !feof(f) && !ferror(f);', True)
    for mode in ('_IONBF', '_IOFBF', '_IOLBF'):
        check('setvbuf', mode + ' and round trip', f'char buf[64]; int status = setvbuf(f, buf, {mode}, 64); '
              'int w = fputc(90, f); rewind(f); ok = !status && w == 90 && fgetc(f) == 90;', True)
    check('setbuf', 'disable buffering and round trip', 'setbuf(f, NULL); int w = fputc(90, f); '
          'rewind(f); ok = w == 90 && fgetc(f) == 90;', True)
    for mode in (-1, 1):
        check('fwide', f'select {mode}, query and attempt reversal',
              f'ok = fwide(f, 0) == 0 && sign(fwide(f, {mode})) == {mode} && '
              f'sign(fwide(f, {-mode})) == {mode} && sign(fwide(f, 0)) == {mode};', True)
    check('fclose', 'close stream with pending output', 'FILE *f = tmpfile(); if (!f) return 2; '
          'int n = fputs("abc", f); ok = fclose(f) == 0 && n >= 0;')


def calendar():
    for seconds, iso, text, weekday, day in [(-1, '1969-12-31', 'Wed Dec 31 23:59:59 1969', 3, 364),
                                              (0, '1970-01-01', 'Thu Jan  1 00:00:00 1970', 4, 0),
                                              (951782400, '2000-02-29', 'Tue Feb 29 00:00:00 2000', 2, 59)]:
        setup = f'time_t t = {seconds}; struct tm *p = gmtime(&t); if (!p) return 7; '
        check('gmtime', f'UTC {seconds}', setup + f'ok = p->tm_year == {int(iso[:4]) - 1900} && '
              f'p->tm_mon == {int(iso[5:7]) - 1} && p->tm_mday == {int(iso[8:])} && '
              f'p->tm_wday == {weekday} && p->tm_yday == {day} && p->tm_isdst == 0;')
        check('asctime', iso, setup + f'char *s = asctime(p); ok = s && !strcmp(s, "{text}\\n");')
        check('difftime', f'{seconds} minus 60', f'ok = difftime({seconds}, 60) == {seconds - 60};')
        for name, kind, lit, cmp in [('strftime', 'char', '', 'strcmp'), ('wcsftime', 'wchar_t', 'L', 'wcscmp')]:
            check(name, f'UTC {seconds}, %Y-%m-%d', setup + f'{kind} s[16]; '
                  f'ok = {name}(s, 16, {lit}"%Y-%m-%d", p) == 10 && !{cmp}(s, {lit}"{iso}");')
    check('localeconv', 'decimal point and thousands separator', 'struct lconv *p = localeconv(); '
          'ok = p && !strcmp(p->decimal_point, ".") && !strcmp(p->thousands_sep, "");')
    check('setlocale', 'select C numeric locale and query it', 'char *s = setlocale(LC_NUMERIC, "C"); '
          'ok = s && !strcmp(s, "C") && !strcmp(setlocale(LC_NUMERIC, NULL), "C");')


formatted()
streams()
calendar()
