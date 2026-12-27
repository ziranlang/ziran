"""NDK stream, descriptor and terminal configuration checks."""

import ndk_buffers
import ndk_options
import ndk_owners
import ndk_settings

SUITES = (ndk_buffers, ndk_settings, ndk_options, ndk_owners)
LIBRARIES = {}


def groups(suites=SUITES):
    result = {}
    for suite in suites:
        for name, label, body in suite.checks():
            cases = result.setdefault(name, {})
            if label in cases:
                raise ValueError(f'Duplicate {name} input: {label}')
            cases[label] = body
    return result


def program(suites=SUITES):
    lines = ['#define _GNU_SOURCE 1', '#include <stdio.h>', '#include <stdlib.h>',
             '#include <string.h>', '#include <errno.h>']
    for suite in suites:
        lines.extend(suite.declarations())
    lines.append('int main(void) {')
    for name, cases in groups(suites).items():
        lines.append(f'  printf("{name}");')
        for body in cases.values():
            lines.append('  { int ok = 0; ' + body + ' printf(" %d", ok); }')
        lines.append('  printf("\\n");')
    return '\n'.join([*lines, '  return 0;', '}', ''])


def parse(text, suites=SUITES):
    outputs = {}
    for row, (name, cases) in zip(text.splitlines(), groups(suites).items(), strict=True):
        key, *values = row.split()
        if key != name or len(values) != len(cases) or set(values) - {'0', '1'}:
            raise ValueError(f'Invalid NDK postcondition output: {row}')
        outputs[key] = list(map(int, values))
    return outputs
