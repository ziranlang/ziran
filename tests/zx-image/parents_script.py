#!/usr/bin/env python3
"""Programs that look at the shared objects of plain values, which the image names.

The program must behave as in Node, in the native runner and in the browser runner,
interpreted and compiled."""
import os
import subprocess

from js_json_adapter import ROOT, run
from parents import browser_driver, split_parents

PROGRAMS = ('tests/zx-image/parents_script.js', 'tests/zxv/parents.js')
# Prints the names of classes, which the bundled browser runner changes.
NATIVE = {'tests/zxv/parents.js'}


# The kinds that small programs name: those that their code can ask for, and the kinds
# where these go on.
NAMED = {
    'console.log("a" + 1);': [],
    'const list = [1, 2]; console.log(list.length, list.indexOf(2));': [],
    'const list = [1]; console.log(list.constructor === Array);':
        [1, 2, 3, 7, 8, 9, 11, 13, 20, 21, 22, 23, 64, 66, 69],
    'import { print } from "ziran"; print({ id: "reverse" }.id);': [],
    'const key = ["map"][0], list: any = [1]; console.log(typeof list[key]);':
        None,
}


def check_named():
    source = ROOT / 'build/parents_kinds.ts'
    for text, kinds in NAMED.items():
        source.write_text(text)
        _, entries = split_parents(build(str(source)).read_bytes())
        named = [entry[0] for entry in entries]
        # Without a list, the parent of lists must be among them.
        if named != kinds if kinds is not None else 2 not in named:
            raise AssertionError((text, named))
    print('PASS kinds named by small programs')


def build(program):
    image = ROOT / 'build/parents_named.zx'
    run('build/ziran-compile', 'build', program, '-o', str(image))
    return image


def main():
    # The generated program imports the SDK's own modules.
    os.environ['ZIRAN_ROOT'] = str(ROOT)
    check_named()
    driver = browser_driver()
    for program in PROGRAMS:
        image = str(build(program))
        expected = run('node', program)
        commands = {'native': ['build/ziran-run', image],
                              'browser': ['node', driver, image],
                              'browser compiled': ['node', driver, image, 'c']}
        if program in NATIVE:
            commands = {'native': commands['native']}
        for name, command in commands.items():
            done = subprocess.run(command, cwd=ROOT, text=True, capture_output=True)
            if done.stdout != expected or done.returncode:
                wrong = [pair for pair in zip(expected.splitlines(), done.stdout.splitlines())
                         if pair[0] != pair[1]]
                raise AssertionError((name, program, wrong[:9], done.stderr[:600]))
        print(f'PASS {program}: ' + ', '.join(commands))


if __name__ == '__main__':
    main()
