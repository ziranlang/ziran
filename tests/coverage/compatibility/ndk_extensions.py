"""Additional NDK probes kept separate from the original ARM and x86 capture."""

from itertools import chain

import ndk_addresses
import ndk_errors
import ndk_locale
import ndk_math_ext
import ndk_search
import ndk_strings
import ndk_streams
import ndk_utilities
import ndk_unicode

SUITES = (ndk_strings, ndk_locale, ndk_streams, ndk_math_ext, ndk_utilities,
          ndk_errors, ndk_unicode, ndk_search, ndk_addresses)
LIBRARIES = {name: 'libm.so' for name, _, _ in ndk_math_ext.checks() if name not in ndk_math_ext.LIBC}


def groups():
    result = {}
    for name, label, body in chain.from_iterable(suite.checks() for suite in SUITES):
        group = result.setdefault(name, {})
        if label in group:
            raise ValueError(f'Duplicate {name} input: {label}')
        group[label] = body
    return result


def program():
    lines = ['#define _GNU_SOURCE 1', '#ifdef __ANDROID__',
             '#define __BIONIC_STRINGS_INLINE extern __inline __attribute__((__gnu_inline__))', '#endif',
             '#include <stdio.h>', '#include <stdlib.h>',
             '#include <string.h>', '#include <wchar.h>', '#include <wctype.h>',
             '#include <locale.h>', '#include <time.h>', '#include <math.h>',
             '#include <netinet/ether.h>', '#include <uchar.h>', '#include <float.h>',
             '#include <fenv.h>', *ndk_utilities.HEADERS,
             '#ifdef __ANDROID__',
             *ndk_errors.DECLARATIONS, *ndk_math_ext.declarations(),
             *ndk_locale.declarations(),
             'extern int isascii(int);', 'extern int toascii(int);']
    # Bionic declares the ffs family as builtins. Force external calls and
    # require each relocation in the object before timing the linked ELF.
    for name, kind in [('ffs', 'int'), ('ffsl', 'long'), ('ffsll', 'long long')]:
        lines.extend([f'extern int call_{name}({kind}) __asm__("{name}");',
                      f'static int (*volatile external_{name})({kind}) = call_{name};',
                      f'#define {name} external_{name}'])
    lines.extend(['#else', '#include <strings.h>', '#include <ctype.h>',
                  'static char *gnu_message(int code, char *buf, size_t n) { return strerror_r(code, buf, n); }',
                  '#undef strerror_r', '#define posix_message strerror_r', '#endif',
                  *ndk_utilities.HELPERS, *ndk_search.HELPERS, 'int main(void) {',
                  '  int printed = putchar_unlocked(33);',
                  '  locale_t loc = newlocale(LC_ALL_MASK, "C", NULL); if (!loc) return 2;'])
    for name, cases in groups().items():
        lines.append(f'  printf("{name}");')
        for body in cases.values():
            lines.append('  { int ok = 0; ' + body + ' printf(" %d", ok); }')
        lines.append('  printf("\\n");')
    return '\n'.join([*lines, '  freelocale(loc);', '  return 0;', '}', ''])


def parse(text):
    if not text.startswith('!'):
        raise ValueError('Invalid unlocked standard output')
    text = text[1:]
    outputs = {}
    for row, (name, cases) in zip(text.splitlines(), groups().items(), strict=True):
        key, *values = row.split()
        if key != name or len(values) != len(cases) or set(values) - {'0', '1'}:
            raise ValueError(f'Invalid NDK extension output: {row}')
        outputs[key] = list(map(int, values))
    return outputs
