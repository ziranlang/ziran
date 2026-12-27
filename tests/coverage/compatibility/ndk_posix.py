"""Additional POSIX behavior with a separate, reproducible NDK capture."""

import ndk_attributes
import ndk_checked
import ndk_libc_predicates
import ndk_local
import ndk_math_ext

SUITES = (ndk_attributes, ndk_libc_predicates, ndk_checked, ndk_local)
INPUTS = (*SUITES, ndk_math_ext)
LIBRARIES = {}


def groups():
    result = {}
    for suite in SUITES:
        for name, label, body in suite.checks():
            group = result.setdefault(name, {})
            if label in group:
                raise ValueError(f'Duplicate {name} input: {label}')
            group[label] = body
    return result


def program():
    lines = ['#define _GNU_SOURCE 1', '#include <stdio.h>', '#include <stdint.h>', '#include <stdlib.h>',
             '#include <errno.h>', '#include <pthread.h>', '#include <spawn.h>', '#include <math.h>',
             '#include <string.h>', '#ifndef __ANDROID__', '#include <ctype.h>', '#endif',
             *ndk_libc_predicates.declarations(), *ndk_checked.declarations(),
             *ndk_local.declarations(), 'int main(void) {']
    for name, cases in groups().items():
        lines.append(f'  printf("{name}");')
        for body in cases.values():
            lines.append('  { int ok = 0; ' + body + ' printf(" %d", ok); }')
        lines.append('  printf("\\n");')
    return '\n'.join([*lines, '  return 0;', '}', ''])


def parse(text):
    outputs = {}
    for row, (name, cases) in zip(text.splitlines(), groups().items(), strict=True):
        key, *values = row.split()
        if key != name or len(values) != len(cases) or set(values) - {'0', '1'}:
            raise ValueError(f'Invalid NDK POSIX output: {row}')
        outputs[key] = list(map(int, values))
    return outputs
