"""Wide stdout, redirected diagnostics and fixed, bounded legacy stdin fixtures."""

SUITES = ()
LIBRARIES = {}


def cases():
    for value in (33, 0x3bb, 0x1f642):
        yield 'putwchar', f'U+{value:04X}', chr(value), f'ok = putwchar({value}) == {value};'
    for name, call in [('wprintf', 'wprintf'), ('vwprintf', 'forward')]:
        for label, expected, args in [
                ('signed padding and hex', '-007:af', 'L"%04d:%x", -7, 175u'),
                ('wide text and literal percent', 'zx%', 'L"%ls%%", L"zx"'),
                ('wide character and field width', '  λ', 'L"%3lc", 955'),
                ('precision and left alignment', 'ab   |', 'L"%-5.2ls|", L"abcd"')]:
            yield name, label, expected, f'ok = {call}({args}) == {len(expected)};'
    for prefix, code, message in [('"file"', 'ENOENT', 'file: No such file or directory'),
                                  ('""', 'EACCES', 'Permission denied'),
                                  ('NULL', 'EINVAL', 'Invalid argument')]:
        yield 'perror', f'{code} with prefix {prefix}', '', f'''
            if (freopen("errors", "w+b", stderr) != stderr || remove("errors")) return 3;
            errno = {code};
            perror({prefix});
            if (fflush(stderr)) return 4;
            rewind(stderr);
            char buf[64] = {{0}};
            ok = fread(buf, 1, sizeof buf, stderr) == {len(message) + 1} &&
                 !memcmp(buf, "{message}\\n", {len(message) + 1}) && feof(stderr) && !ferror(stderr);'''
    # gets has no capacity argument. Its only input is a private file whose
    # entire contents, including the terminator, fit inside the destination.
    for label, data, expected in [('two lines', 'abc\\ndef\\n', 'abc'), ('empty line', '\\n', ''),
                                  ('final line without newline', 'xyz', 'xyz'), ('empty file', '', None)]:
        result = ('!p && buf[0] == 42 && feof(stdin)' if expected is None else
                  f'p == buf && !strcmp(buf, "{expected}") && buf[{len(expected) + 1}] == 42')
        if label == 'two lines':
            result += ' && getchar() == 100'
        yield 'gets', label, '', f'''
            char buf[16];
            const char data[] = "{data}";
            if (sizeof data > sizeof buf) return 5;
            FILE *f = fopen("lines", "wb");
            if (!f || fwrite(data, 1, sizeof data - 1, f) != sizeof data - 1 || fclose(f)) return 6;
            if (freopen("lines", "rb", stdin) != stdin || remove("lines")) return 7;
            memset(buf, 42, sizeof buf);
            char *p = gets(buf);
            ok = {result} && !ferror(stdin);'''
    yield 'exit', 'zero status and two handlers in reverse order', 'BA', 'exit(0); return 8;'


def groups():
    checks = {}
    for name, label, _, body in cases():
        checks.setdefault(name, {})[label] = body
    return checks


def program():
    # Keep stdout wide-oriented throughout, including the result markers.
    lines = [r'''#define _GNU_SOURCE 1
#include <errno.h>
#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
static int forward(const wchar_t *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  int n = vwprintf(fmt, args);
  va_end(args);
  return n;
}
static void first(void) { fwprintf(stdout, L"A|exit 1\n"); }
static void second(void) { fwprintf(stdout, L"B"); }
int main(void) {
  if (!setlocale(LC_ALL, "C.UTF-8")) return 2;''']
    for name, _, _, body in cases():
        if name == 'exit':
            lines.append('  if (fflush(stdout) || ferror(stdout) || atexit(first) || atexit(second)) return 9;')
            lines.append('  ' + body)
            continue
        lines.append('  { int ok = 0; ' + body + f' fwprintf(stdout, L"|{name} %d\\n", ok); }}')
    lines.extend(['}', ''])
    return '\n'.join(lines)


def parse(text):
    if not text.endswith('\n'):
        raise ValueError('Truncated NDK console output')
    results = {}
    for row, (name, _, expected, _) in zip(text[:-1].split('\n'), cases(), strict=True):
        output, sep, marker = row.rpartition('|')
        if not sep or marker not in (name + ' 1', name + ' 0'):
            raise ValueError(f'Invalid NDK console output: {row!r}')
        results.setdefault(name, []).append(int(output == expected and marker.endswith(' 1')))
    return results
