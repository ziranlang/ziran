"""The same C function becomes the same code in every program.

Texts and functions have a number of their program. Programs with more of them before a
shared file give its code other numbers, and one of those can equal a register."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = Path(os.environ.get('ZIRAN_COMPILER', ROOT / 'build/ziran-compile'))
RECORDS = 150
# Each pointer holds the address of its record in a register of its own during the calls
# in the middle, so any number that is taken for a register keeps a record in memory.
SHARED = '''
#include <complex.h>
#include <zx.h>
typedef struct { int x, y; } Pair;
int called(int a) { int s = 0; for (int i = 0; i < a; i++) s += i * a; return s; }
int fields(int a) {
''' + ''.join(f'    Pair p{i} = {{a, {i}}}, *q{i} = &p{i};\n' for i in range(RECORDS)) + '''
    int s = called(a);
    double _Complex z = a + s * I;
    s += (int)creal(z * z);
    zx_value text = zx_method(zx("ab"), "slice", 1);
    s += (int)zx_number(zx_method(text, "indexOf", "b"));
    s += zxv_is_number(zxv_service("clock"));
''' + ''.join(f'    s += q{i}->x * q{i}->y;\n' for i in range(RECORDS)) + '''    return s;
}
'''


def shape(folder, count):
    """The instructions of fields() behind COUNT other functions and texts."""
    pads = ''.join(f'const char *pad{i}(void) {{ return "pad {i}"; }}\n' for i in range(count))
    source, image = folder / f'p{count}.c', folder / f'p{count}.zx'
    calls = ' + '.join(['0', *(f'pad{i}()[0]' for i in range(count))])
    source.write_text(f'{pads}#include "shared.h"\nint main(void) {{ return ({calls} + fields(3)) == 1; }}\n')
    subprocess.run([HOST, 'build', source, '--target', 'zx', '-o', image], check=True, cwd=ROOT)
    graph = json.loads(subprocess.check_output([HOST, 'inspect', image, '--graph'], cwd=ROOT))
    return [[op['op'] for block in fn['blocks'] for op in block['instructions']]
            for fn in graph['graph']['functions'] if fn['name'] == 'fields']


def main():
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        (folder / 'shared.h').write_text(SHARED)
        first = shape(folder, 0)
        assert first and all(first)
        kept = [op for ops in first for op in ops if op in ('load', 'store')]
        assert not kept, f'a number was taken for a register: {len(kept)} accesses to records in memory'
        for count in range(1, 9):
            assert shape(folder, count) == first, f'{count} functions and texts before change fields()'
    print('PASS a C function is the same code behind 9 different numbers of functions and texts')


if __name__ == '__main__':
    sys.exit(main())
