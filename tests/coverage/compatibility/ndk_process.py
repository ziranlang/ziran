"""Portable C process state and stream checks against real Bionic calls."""

# The capture validates the exact bytes as well as each function's return value.
PREFIX = '-007:zx|+009:af|!ok\n'
OUTPUT = [
    '  int printed = printf("%04d:%s|", -7, "zx");',
    '  int forwarded = call_vprintf("%+04d:%x|", 9, 175u);',
    '  int character = putchar(33);',
    '  int line = puts("ok");',
]
HEADERS = ['#include <signal.h>']
WRAPPERS = [
    'static volatile sig_atomic_t received;',
    'static void note(int number) { received = number; }',
    'static int call_vprintf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); '
    'int n = vprintf(fmt, ap); va_end(ap); return n; }',
]


def register(check, wrappers):
    check('printf', 'zero-padded decimal and text, exact stdout', 'ok = printed == 8;')
    check('vprintf', 'signed decimal and hex, exact stdout', 'ok = forwarded == 8;')
    check('putchar', 'ASCII ! on stdout', 'ok = character == 33;')
    check('puts', 'ok followed by newline on stdout', 'ok = line >= 0;')
    for name in ('fopen', 'freopen', 'rename', 'remove'):
        check(name, 'reopen, append, rename and unlink while open',
              'FILE *f = fopen("first", "wb"); if (!f || fputc(65, f) != 65) return 8; '
              'if (freopen("first", "ab", f) != f || fputc(66, f) != 66 || fclose(f)) return 9; '
              'if (rename("first", "second") || fopen("first", "rb")) return 10; '
              'f = fopen("second", "rb"); if (!f || remove("second")) return 11; '
              'ok = !fopen("second", "rb") && fgetc(f) == 65 && fgetc(f) == 66 && fgetc(f) == EOF; '
              'if (fclose(f)) return 12;')
    for wide in (False, True):
        kind, lit, getchar, end = ('wchar_t', 'L', 'getwchar', 'WEOF') if wide else ('char', '', 'getchar', 'EOF')
        scan = 'wscanf' if wide else 'scanf'
        wrappers.append(f'static int call_v{scan}(const {kind} *fmt, ...) {{ va_list ap; va_start(ap, fmt); '
                        f'int n = v{scan}(fmt, ap); va_end(ap); return n; }}')
        setup = ('FILE *f = fopen("input", "wb"); if (!f || fputs("-37:Af?", f) < 0 || fclose(f)) return 13; '
                 'if (freopen("input", "rb", stdin) != stdin || remove("input")) return 14; ')
        check(getchar, 'read redirected stdin to EOF', setup +
              f'const char *s = "-37:Af?"; ok = 1; while (*s) if ({getchar}() != *s++) ok = 0; '
              f'if ({getchar}() != {end} || !feof(stdin)) ok = 0;')
        for name, call in [(scan, scan), ('v' + scan, 'call_v' + scan)]:
            check(name, 'redirected stdin, two conversions and trailing delimiter', setup +
                  f'int d = 0; unsigned x = 0; int n = {call}({lit}"%d:%x", &d, &x); '
                  f'ok = n == 2 && d == -37 && x == 175 && {getchar}() == 63 && {getchar}() == {end};')
    for name in ('signal', 'raise'):
        check(name, 'deliver SIGINT to handler, then ignore and restore',
              'received = 0; void (*old)(int) = signal(SIGINT, note); if (old == SIG_ERR) return 15; '
              'ok = !raise(SIGINT) && received == SIGINT; received = 0; '
              'if (signal(SIGINT, SIG_IGN) == SIG_ERR || raise(SIGINT) || received) ok = 0; '
              'if (signal(SIGINT, old) == SIG_ERR) return 16;')
    check('time', 'time pointer equals return value',
          'time_t t = 0; time_t now = time(&t); ok = now != (time_t)-1 && now == t;')
    check('clock', 'available and nondecreasing',
          'clock_t a = clock(); clock_t b = clock(); ok = a != (clock_t)-1 && b != (clock_t)-1 && b >= a;')
    check('getenv', 'controlled value and absent name',
          'char *s = getenv("ZIRAN_NDK_TEST"); ok = s && !strcmp(s, "api35") && !getenv("ZIRAN_NDK_ABSENT");')
    for name in ('localtime', 'mktime', 'ctime'):
        check(name, 'UTC0 leap day and next-day normalization',
              'time_t t = 951782400; struct tm *p = localtime(&t); if (!p) return 17; struct tm start = *p; struct tm next = start; '
              'next.tm_mday++; char *s = ctime(&t); ok = s && !strcmp(s, "Tue Feb 29 00:00:00 2000\\n") && '
              'start.tm_year == 100 && start.tm_mon == 1 && start.tm_mday == 29 && start.tm_hour == 0 && '
              'mktime(&next) == t + 86400 && next.tm_mon == 2 && next.tm_mday == 1 && next.tm_wday == 3;')
