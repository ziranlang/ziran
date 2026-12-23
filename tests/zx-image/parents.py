#!/usr/bin/env python3
"""Find the parents that an image names for its classes.

parents.c looks at the parents and parents_order.c at when each is made, in the
native runner and in the browser runner, interpreted and compiled."""
import json
import struct
import subprocess
import sys

from js_json_adapter import ROOT, run

sys.path.insert(0, str(ROOT / 'spec/zx-spec/tests'))
import canonical

FEATURE, LINES = 16, 32
PROGRAMS = {
    'parents': ((128, 'make_base', 0, ('constructor', 'shared')),
                (129, 'make_derived', 128, ('constructor', 'own')),
                (130, 'make_late', 0, ('fine',)),
                (131, 'make_cycle', 0, ('fine',))),
    'parents_order': ((128, 'shape_parent', 0, ('area', 'name')),
                      (129, 'square_parent', 128, ('side', 'name')),
                      (130, 'failing_parent', 0, ('name',)),
                      (131, 'endless_parent', 0, ('name',)),
                      (132, 'unnamed_parent', 0, ('name',)),
                      (133, 'user_parent', 0, ('name',)),
                      (134, 'shape_parent', 0, ('area', 'name')),
                      (135, 'shape_parent', 0, ('area', 'name')),
                      (136, 'shape_parent', 0, ('area', 'name'))),
    'parents_methods': ((2, 'method_parent', 0, ('join', 'slice')),
                        (9, 'method_parent', 0, ('slice',))),
    'parents_added': tuple((kind, 'value_parent', 0, ('tag', *names)) for kind, names in (
        (2, ('join', 'slice')), (7, ()), (8, ()), (9, ('slice',)))),
    'parents_calls': ((128, 'shapeParent', 0, ('count', 'label', 'rest', 'scale')),
                      (129, 'squareParent', 128, ('label',))),
    'parents_few': ((7, 'truth_parent', 0, ('tag',)),),
    'parents_values': ((1, 'named_parent', 0, ('shared', 'tag')),
                       *((kind, 'named_parent', 1, ('tag',))
                         for kind in (2, 3, 4, 7, 8, 9, 10, 11, 12, 20, 32, 51, *range(64, 73))))}
# These look at values without a parent, and at when each parent is made. In the browser
# runner plain values are the browser's own and keep its parents.
NATIVE = {'parents_few', 'parents_values'}
SUFFIXES = {'parents_added': 'ts', 'parents_calls': 'js', 'parents_methods': 'ts'}
# The error that ends a program.
ERRORS = {'parents_order': 'a parent has a key that its image does not name'}
DRIVER = """
import fs from "node:fs";
import { decode } from "./src/zx/format.ts";
import { installReader } from "./src/zx/reader.ts";
import reader from READER;
import { Runtime } from "./src/platform/web/runtime.ts";
import { compileSource } from "./src/platform/web/compile.ts";
installReader(reader);
const program = decode(fs.readFileSync(process.argv[2]));
const write = (text, kind) => process.stdout.write(kind === "line" ? text + "\\n" : text);
const runtime = new Runtime(program, { write });
if (process.argv[3]) {
  runtime.installCompiled((0, eval)(`(${compileSource(program)})`));
}
await runtime.start();
"""


def words(*values):
    return struct.pack(f'<{len(values)}I', *values)


def texts(data):
    """The number of each ASCII text of the image."""
    found, at = {}, 20
    for number in range(struct.unpack_from('<I', data, 16)[0]):
        head, = struct.unpack_from('<I', data, at)
        size = head & ~1 if head & 1 else head // 2
        if not head & 1:
            found[data[at + 4:at + 4 + size].decode('ascii')] = number
        at += 4 + size + -size % 4
    return found


def without_lines(data):
    """The image without its table of source lines, which comes last when there is one."""
    features, = struct.unpack_from('<I', data, 12)
    if not features & LINES:
        return data
    count = len(canonical.Image(data).functions)
    for start in range(len(data) - 4, 20, -4):
        size, = struct.unpack_from('<I', data, start)
        if size < count or start + 4 + size + -size % 4 != len(data):
            continue
        at = start + 4
        for _ in range(count):
            shift = length = 0
            while at < len(data) and data[at] & 128:
                length, shift, at = length | (data[at] & 127) << shift, shift + 7, at + 1
            if at < len(data):
                length |= data[at] << shift
            at += 1 + length
        if at == start + 4 + size:
            return data[:8] + words(start, features & ~LINES) + data[16:start]
    raise AssertionError('no table of lines')


def split_parents(data):
    """The image without its tables of parents and lines, and the entries of the first."""
    data = without_lines(data)
    if not struct.unpack_from('<I', data, 12)[0] & FEATURE:
        return data, []
    for start in range(20, len(data), 4):
        count, *_ = struct.unpack_from('<I', data, start)
        at, entries = start + 4, []
        while 0 < count <= 200 and len(entries) < count and at + 16 <= len(data):
            kind, maker, base, size = struct.unpack_from('<4I', data, at)
            if size > 100 or not (entries[-1][0] if entries else 0) < kind < 1 << 15:
                break
            at += 16 + 4 * size
            if at <= len(data):
                entries.append((kind, maker, base, struct.unpack_from(f'<{size}I', data, at - 4 * size)))
        if at == len(data) and len(entries) == count > 0:
            return data[:start], entries
    raise AssertionError('no table of parents')


def name_parents(image, table, keep):
    """Adds these parents. Of those that the compiler named, plain values keep theirs
    only on request."""
    details = json.loads(run('build/ziran-compile', 'inspect', str(image), '--details'))
    functions = {f['name']: i for i, f in enumerate(details['functionTable'])}
    data, known = split_parents(image.read_bytes())
    numbers = texts(data)
    entries = {entry[0]: entry for entry in known if keep or entry[0] >= 128}
    for kind, maker, base, names in table:
        entries[kind] = kind, functions[maker], base, sorted(numbers[name] for name in names)
    added = words(len(entries))
    for kind, maker, base, names in sorted(entries.values()):
        added += words(kind, maker, base, len(names), *names)
    features, = struct.unpack_from('<I', data, 12)
    head = data[:8] + words(len(data) + len(added), features | FEATURE)
    image.write_bytes(head + data[16:] + added)


def browser_driver():
    driver = ROOT / 'build/parents.mjs'
    reader = run('node', 'tools/web/reader.mjs').strip()
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
        '--target=es2022', '--loader:.wasm=binary', '--outfile=' + str(driver),
        input=DRIVER.replace('READER', repr(reader)))
    return str(driver)


def main():
    driver = browser_driver()
    for program, table in PROGRAMS.items():
        image = ROOT / f'build/{program}.zx'
        suffix = SUFFIXES.get(program, 'c')
        run('build/ziran-compile', 'build', f'tests/zx-image/{program}.{suffix}',
            '-o', str(image))
        # The start code of JavaScript and TypeScript needs the parents of its values.
        name_parents(image, table, suffix != 'c')
        expected = (ROOT / f'tests/zx-image/{program}.txt').read_text()
        error = ERRORS.get(program)
        commands = {'native': ['build/ziran-run', str(image)],
                    'browser': ['node', driver, str(image)],
                    'browser compiled': ['node', driver, str(image), 'c']}
        for name, command in commands.items():
            if name != 'native' and program in NATIVE:
                continue
            done = subprocess.run(command, cwd=ROOT, text=True, capture_output=True)
            if (done.stdout != expected or bool(done.returncode) != bool(error)
                    or error and error not in done.stderr):
                raise AssertionError((name, program, done.stdout, done.stderr[:600]))
        print(f'PASS {program}: ' + ('native' if program in NATIVE else ', '.join(commands)))


if __name__ == '__main__':
    main()
