"""Portable C process state and stream checks against real Bionic calls."""

# The capture validates the exact bytes as well as each function's return value.
PREFIX = '>-007:zx|+009:af|!ok\n'
OUTPUT = [
    '  int marker = fputc(62, stdout);',
    '  int flushed = fflush(stdout);',
    '  int printed = printf("%04d:%s|", -7, "zx");',
    '  int forwarded = call_vprintf("%+04d:%x|", 9, 175u);',
    '  int character = putchar(33);',
    '  int line = puts("ok");',
]
# Bionic math.h normally classifies through macros. Call the symbols in
# libc.a and let the relocation check reject a folded or inlined probe.
HEADERS = ['#include <signal.h>', '#include <setjmp.h>', '#ifdef __ANDROID__']
PREDICATES = {'isfinite': (1, 1, 1, 0, 0, 0), 'isinf': (0, 0, 0, 1, 1, 0),
              'isnan': (0, 0, 0, 0, 0, 1), 'isnormal': (0, 1, 1, 0, 0, 0)}
for name in PREDICATES:
    HEADERS.extend([f'#undef {name}', f'extern int {name}(double);'])
HEADERS.append('#endif')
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
    for name, truth in PREDICATES.items():
        values = ('-0.0', '1.25', '-3.5', 'INFINITY', '-INFINITY', 'NAN')
        test = ' && '.join(f'!!{name}({x}) == {y}' for x, y in zip(values, truth, strict=True))
        check(name, 'negative zero, signed finite values, both infinities and NaN', f'ok = {test};')
    check('free', 'null and allocated block, independent allocation stays writable',
          'unsigned char *p = malloc(8); unsigned char *q = malloc(8); if (!p || !q) return 18; '
          'p[0] = 7; q[0] = 11; free(p); free(NULL); q[7] = 23; ok = q[0] == 11 && q[7] == 23; free(q);')
    for name in ('srand', 'rand'):
        check(name, 'repeat seed 37, change to 91, compare 16 draws and range',
              'int seq[16]; int changed = 0; ok = 1; srand(37); '
              'for (int i = 0; i < 16; i++) { seq[i] = rand(); if (seq[i] < 0 || seq[i] > RAND_MAX) ok = 0; } '
              'srand(91); for (int i = 0; i < 16; i++) if (rand() != seq[i]) changed = 1; '
              'srand(37); for (int i = 0; i < 16; i++) if (rand() != seq[i]) ok = 0; ok = ok && changed;')
    for name in ('setjmp', 'longjmp'):
        check(name, 'restore control and volatile state, map zero to one and retain 17',
              'jmp_buf env; volatile int stage = 0; switch (setjmp(env)) { '
              'case 0: stage = 3; longjmp(env, 0); break; '
              'case 1: if (stage != 3) return 19; stage = 9; longjmp(env, 17); break; '
              'case 17: ok = stage == 9; break; default: return 20; }')
    check('stdin', 'read redirected bytes, clear end of file',
          'FILE *f = fopen("input", "wb"); if (!f || fputs("abc", f) < 0 || fclose(f)) return 21; '
          'if (freopen("input", "rb", stdin) != stdin || remove("input")) return 22; '
          'char s[4] = {0}; ok = fread(s, 1, 4, stdin) == 3 && !strcmp(s, "abc") && feof(stdin); '
          'clearerr(stdin); ok = ok && !feof(stdin) && !ferror(stdin);')
    check('stderr', 'redirect, flush, rewind and read the written bytes',
          'if (freopen("second", "w+b", stderr) != stderr || remove("second")) return 23; '
          'if (fputs("note", stderr) < 0 || fflush(stderr)) return 24; rewind(stderr); '
          'char s[6] = {0}; ok = fread(s, 1, 5, stderr) == 4 && !strcmp(s, "note") && feof(stderr);')
    check('stdout', 'write marker to standard output, flush and check errors',
          'ok = marker == 62 && !flushed && !ferror(stdout);')
    check('tmpnam', 'two distinct nonempty names, caller-supplied buffers',
          'char a[L_tmpnam], b[L_tmpnam]; ok = tmpnam(a) == a && *a && tmpnam(b) == b && *b && strcmp(a, b);')
