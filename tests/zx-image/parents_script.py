#!/usr/bin/env python3
"""Make every shared object of a program with ziran/javascript/parents.

The program must behave as in Node, in the native runner and in the browser runner,
interpreted and compiled."""
import json
import os
import subprocess

from js_json_adapter import ROOT, run
from parents import browser_driver, name_parents, texts

PROGRAMS = ('tests/zx-image/parents_script.js', 'tests/zxv/parents.js')
# Prints the names of classes, which the bundled browser runner changes.
NATIVE = {'tests/zxv/parents.js'}
# Each kind of value with its maker and the kind its parent goes on at.
MAKERS = {1: ('recordParent', 0), 2: ('listParent', 1), 3: ('functionParent', 1),
          4: ('asyncParent', 3), 5: ('generatorFunctionParent', 3),
          6: ('asyncGeneratorFunctionParent', 3), 7: ('truthParent', 1),
          8: ('numberParent', 1), 9: ('textParent', 1), 10: ('bigParent', 1),
          11: ('symbolParent', 1), 12: ('promiseParent', 1), 13: ('iteratorParent', 1),
          14: ('asyncIteratorParent', 1), 15: ('generatorParent', 13),
          16: ('asyncGeneratorParent', 14),
          **{kind: ('itemsParent', 13) for kind in range(20, 24)},
          17: ('viewParent', 1),
          **{kind: ('numericParent', 1 if kind in (49, 60, 63) else 17)
             for kind in range(49, 64)},
          32: ('mapParent', 1), 33: ('setParent', 1), 34: ('weakMapParent', 1),
          35: ('weakSetParent', 1), 36: ('weakRefParent', 1), 37: ('registryParent', 1),
          64: ('errorParent', 1), 65: ('evalErrorParent', 64),
          66: ('rangeErrorParent', 64), 67: ('referenceErrorParent', 64),
          68: ('syntaxErrorParent', 64), 69: ('typeErrorParent', 64),
          70: ('uriErrorParent', 64), 71: ('aggregateErrorParent', 64),
          72: ('suppressedErrorParent', 64)}
# The keys of each shared object, asked from Node.
KEYS = """
const up = Object.getPrototypeOf, later = up(up(async function* () {}.prototype));
const own = {
  1: Object.prototype, 2: Array.prototype, 3: Function.prototype, 4: up(async () => 1),
  5: up(function* () {}), 6: up(async function* () {}), 7: Boolean.prototype,
  8: Number.prototype, 9: String.prototype, 10: BigInt.prototype, 11: Symbol.prototype,
  12: Promise.prototype, 13: Iterator.prototype, 14: up(later), 15: up(function* () {}.prototype), 16: later,
  20: up([].values()), 21: up(""[Symbol.iterator]()), 22: up(new Map().keys()),
  23: up(new Set().keys()), 32: Map.prototype, 33: Set.prototype, 34: WeakMap.prototype,
  17: up(Uint8Array.prototype), 49: ArrayBuffer.prototype, 51: Uint8Array.prototype,
  50: Int8Array.prototype, 60: DataView.prototype, 63: SharedArrayBuffer.prototype,
  35: WeakSet.prototype, 36: WeakRef.prototype, 37: FinalizationRegistry.prototype,
  64: Error.prototype, 65: TypeError.prototype
};
const names = {};
for (const kind in own) names[kind] = Object.getOwnPropertyNames(own[kind]);
names[64].push("stack");
names[51].push("toBase64", "toHex", "setFromBase64", "setFromHex");
names[60].push("getFloat16", "setFloat16");
console.log(JSON.stringify(names));
"""


def key_kind(kind):
    """The kind in KEYS that has the same keys."""
    return 65 if kind > 64 else 50 if 51 < kind < 63 and kind != 60 else kind


def build(program, keys):
    makers = sorted({maker for maker, _ in MAKERS.values()} - {'promiseParent'})
    every = sorted({name for names in keys.values() for name in names})
    head = (f'import {{ {", ".join(makers)} }} from "ziran/javascript/parents";\n'
            f'import {{ promiseParent }} from "ziran/javascript/promise";\n'
            f'if (Date.now() < 0) [promiseParent, {", ".join(makers)}].concat({json.dumps(every)})'
            '.map(String);\n')
    source = ROOT / 'build/parents_named.js'
    source.write_text(head + (ROOT / program).read_text())
    image = ROOT / 'build/parents_named.zx'
    run('build/ziran-compile', 'build', str(source), '-o', str(image))
    known = texts(image.read_bytes())
    table = [(kind, maker, base, [name for name in keys[str(key_kind(kind))] if name in known])
             for kind, (maker, base) in sorted(MAKERS.items())]
    name_parents(image, table)
    return image


def main():
    # The generated program imports the SDK's own modules.
    os.environ['ZIRAN_ROOT'] = str(ROOT)
    keys = json.loads(run('node', '-e', KEYS))
    driver = browser_driver()
    for program in PROGRAMS:
        image = str(build(program, keys))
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
