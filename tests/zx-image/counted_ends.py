#!/usr/bin/env python3
"""Loops that count to the last number of 32 bits, against Node and in C.

LLVM counts such a loop in 32 bits instead of with doubles and forgets the number after
the last one, so that the loop never ends. See codegen/native/counted_ends.h. The
programs write that end in every way that LLVM finds out by itself, with each comparison
and different steps, up and down.

    python3 tests/zx-image/counted_ends.py
"""
import subprocess
import sys
import tempfile
from pathlib import Path

from loop_shapes import SHOW, check

ROOT = Path(__file__).resolve().parents[2]
ENDS = {
    'plain': ('', '{0}'),
    'named': ('const end = {0};', 'end'),
    'less': ('const size = {1};', '(size - {2})'),
    'half': ('const size = {0} * 2;', 'size / 2'),
    'either': ('const end = n > 1 ? {0} : {0};', 'end'),
    'found': ('let end = {0} - {2} * 5; while (end !== {0}) end += {2};', 'end'),
    'most': ('', 'Math.max({0}, {0} - 5)'),
    'given': ('const end = same({0});', 'end'),
    'asked': ('', 'top.end'),
}
TESTS = ['j {within} {end}', '{end} {mirrored} j', '!(j {beyond} {end})']
INNER = 'for (let h = 0; h !== n; h++) if (++turns > 400) return turns;'


def programs():
    lines = [SHOW, 'const same = (x: number): number => x;']
    calls = []
    for last, sign in ((2147483647, 1), (-2147483648, -1), (2147483646, 1), (-2147483647, -1)):
        words = {'within': '<=', 'beyond': '>', 'mirrored': '>='} if sign > 0 else {'within': '>=', 'beyond': '<', 'mirrored': '<='}
        for name, (before, end) in ENDS.items():
            before, end = (part.format(last, last + sign, sign) for part in (before, end))
            for n, test in enumerate(TESTS):
                function = f'{name}{len(calls)}'
                test = test.format(end=end, **words)
                step = (1, 1, 3)[n] * sign
                head = f'let j = {last - 8 * sign}; {test}; j += {step}'
                lines.append(f'function {function}(n: number, top: any): number {{ let turns = 0; {before} for ({head}) {INNER} return turns; }}')
                calls.append(f'console.log("{function}", {function}(2, {{ end: {last} }}), {function}(1, {{ end: {last - 3 * sign} }}));')
        breaks = f'for (let j = {last - 8 * sign}; ; j += {sign}) {{ if (j {words["beyond"]} {last}) break; {INNER} }}'
        lines.append(f'function broken{len(calls)}(n: number): number {{ let turns = 0; {breaks} return turns; }}')
        calls.append(f'console.log("broken", broken{len(calls)}(2));')
    return '\n'.join(lines + calls)


C = '''#include <stdio.h>
static int up(int n) { int turns = 0; for (double j = 2147483639; j <= 2147483647; j++) for (int h = 0; h != n; h++) if (++turns > 400) return turns; return turns; }
static int down(int n) { int turns = 0; for (double j = -2147483640; j >= -2147483648.0; j -= 2) for (int h = 0; h != n; h++) if (++turns > 400) return turns; return turns; }
int main(void) { printf("%d %d\\n", up(2), down(2)); return 0; }
'''


def main():
    check('counted-ends', programs())
    with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
        source = Path(folder) / 'ends.c'
        source.write_text(C)
        subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '--target', 'native', '-o', source.with_suffix('')], check=True, capture_output=True)
        result = subprocess.run([source.with_suffix('')], capture_output=True, text=True, timeout=60)
        if (result.returncode, result.stdout) != (0, '18 10\n'):
            sys.exit(f'FAIL counted-ends in C: {result}')
        print('PASS counted-ends in C')


if __name__ == '__main__':
    main()
