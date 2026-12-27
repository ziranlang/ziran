"""Check libc and shared math generators together across C translation units."""

import os
from pathlib import Path
import tempfile

import ndk_behavior as behavior


def unit(work, name, body, math_first):
    header = behavior.ROOT / 'modules/math/ziran_math.h'
    math = f'#include "{os.path.relpath(header, work)}"'
    headers = [math, '#include <stdlib.h>']
    if not math_first:
        headers.reverse()
    return '\n'.join(['#define _GNU_SOURCE 1', *headers, '#include <zx.h>', f'''
static Value {name}(Value args) {{
    ZxMathRandom left, right;
    zx_random_seed(&left, 71);
    zx_random_seed(&right, 71);
    double sample = zx_random_unit(&left);
    {body}
    if (sample != zx_random_unit(&right)) {{
        return zxv_number(-1);
    }}
    return zxv_number(draw);
}}

static void zx_module_init(void) {{
    zxv_export("{name}", zxv_callback({name}));
}}
'''])


def main():
    with tempfile.TemporaryDirectory(prefix='ndk-random-') as directory:
        work = Path(directory)
        (work / 'first.c').write_text(unit(work, 'first', 'srand(1); long draw = random();', False))
        (work / 'second.c').write_text(unit(work, 'second', 'int draw = rand();', True))
        entry, image, binary = work / 'main.mjs', work / 'calls.zx', work / 'calls'
        entry.write_text('''import {print} from "ziran";
import {first} from "./first.c";
import {second} from "./second.c";
export function main() {
    print(first());
    print(second());
}
''')
        behavior.command(behavior.COMPILER, 'build', entry, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', binary)
        for command in ([behavior.RUNNER, image], [binary]):
            actual = behavior.command(*command).split()
            if actual != ['1804289383', '846930886']:
                raise ValueError(f'{command[0].name} returned {actual}')
            print(command[0].name, 'shared libc sequence and independent math state passed')


if __name__ == '__main__':
    main()
