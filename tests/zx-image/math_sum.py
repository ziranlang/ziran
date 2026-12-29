#!/usr/bin/env python3
"""Independent exact-sum oracle and shared C99/native/portable consumers."""
import ctypes
from fractions import Fraction
import math
import os
from pathlib import Path
import random
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(*args, **kwargs):
    result = subprocess.run([str(arg) for arg in args], cwd=ROOT,
                            capture_output=True, text=True, timeout=300, **kwargs)
    if result.returncode:
        raise RuntimeError(f'{args}: {result.stdout[-3000:]}{result.stderr[-3000:]}')
    return result.stdout


def bits(value):
    return struct.pack('<d', value)


def expected(values):
    total = sum(map(Fraction.from_float, values), Fraction())
    try:
        return float(total)
    except OverflowError:
        return math.inf if total > 0 else -math.inf


def main():
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache'))
    scratch = cache / 'ziran/tests/math-sum'
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as directory:
        work = Path(directory)
        env = dict(os.environ, TMPDIR=str(work), ZIRAN_ROOT=str(ROOT))
        for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
            env.pop(name, None)
        env['HARMONY_DESKTOP_RECOVERY'] = '0'
        cc = os.environ.get('CC', 'cc')
        test = ROOT / 'modules/math/tests/sum.c'
        run(cc, '-std=c99', '-Wall', '-Wextra', '-Werror', '-O1',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            test, '-lm', '-o', work / 'sum-test', env=env)
        run(work / 'sum-test', env=env)
        unsupported = work / 'unsupported.c'
        unsupported.write_text('#include <float.h>\n#undef DBL_MANT_DIG\n'
                               '#define DBL_MANT_DIG 64\n'
                               f'#include "{ROOT}/modules/math/sum.h"\n')
        rejection = subprocess.run([ROOT / 'tests/standalone-cc', '-std=c99', '-c', str(unsupported),
                                    '-o', str(work / 'unsupported.o')],
                                   capture_output=True, text=True, env=env)
        assert rejection.returncode and 'ZiranSumBinary64' in rejection.stderr
        bridge = work / 'sum.c'
        bridge.write_text(f'#include "{ROOT}/modules/math/sum.h"\n'
                          'double sum_values(const double *values, size_t n) {\n'
                          ' ZiranSum sum; ziran_sum_init(&sum);\n'
                          ' for(size_t i=0;i<n;i++) if(!ziran_sum_add(&sum, values[i])) return NAN;\n'
                          ' return ziran_sum_result(&sum, 0);\n}\n')
        run(cc, '-std=c99', '-Wall', '-Wextra', '-Werror', '-O2', '-shared',
            '-fPIC', bridge, '-lm', '-o', work / 'sum.so', env=env)
        library = ctypes.CDLL(str(work / 'sum.so'))
        library.sum_values.argtypes = [ctypes.POINTER(ctypes.c_double), ctypes.c_size_t]
        library.sum_values.restype = ctypes.c_double
        rng = random.Random(0x5a583031)
        vectors = [[], [1e100, 1, -1e100], [1, 2**-53, 2**-1074],
                   [float.fromhex('0x1.fffffffffffffp1023')] * 2,
                   [-1, -2**-53, -2**-1074]]
        for _ in range(1000):
            values = []
            for _ in range(rng.randrange(1, 40)):
                value = struct.unpack('<d', rng.getrandbits(64).to_bytes(8, 'little'))[0]
                if math.isfinite(value):
                    values.append(value)
                    if rng.randrange(3) == 0:
                        values.append(-value)
            rng.shuffle(values)
            vectors.append(values)
        header = os.path.relpath(ROOT / 'modules/math/sum.h', work)
        portable = ['#include <assert.h>', f'#include "{header}"',
                    'int main(void) { ZiranSum sum;']
        for index, values in enumerate(vectors):
            values = list(map(float, values))
            wanted = expected(values)
            actual = library.sum_values((ctypes.c_double * len(values))(*values), len(values))
            assert bits(actual) == bits(wanted), (index, values, actual, wanted)
            if index < 40:
                portable.append('ziran_sum_init(&sum);')
                portable.extend(f'assert(ziran_sum_add(&sum, {value.hex()}));' for value in values)
                literal = wanted.hex() if math.isfinite(wanted) else ('-' if wanted < 0 else '') + 'INFINITY'
                portable.append(f'assert(ziran_sum_result(&sum, 0) == {literal});')
        portable.append('return 0;}')
        (work / 'vectors.c').write_text('\n'.join(portable))
        sources = [test, work / 'vectors.c']
        ts = work / 'consumer.ts'
        adapter = os.path.relpath(ROOT / 'tests/zx-image/math-sum.c', work)
        ts.write_text(f'import {{sumFinite}} from "{adapter}";\n'
                      'import {print} from "ziran";\n'
                      'import {probe as jsProbe} from "./math.mjs";\n'
                      'export function probe(): number {\n'
                      ' if (jsProbe() !== 43) throw new Error("JS adapter");\n'
                      ' if (sumFinite([1e100, 1, -1e100]) !== 1) throw new Error("cancel");\n'
                      ' if (sumFinite([1, 2, 40]) !== 43) throw new Error("sum");\n'
                      ' return 43;\n}\nexport function main() { print(probe()); }\n')
        sources.append(ts)
        js = work / 'math.mjs'
        js.write_text('''export function probe() {
 const sum = Math.sumPrecise;
 if (sum([1e100, 1, -1e100]) !== 1) throw new Error("cancel");
 if (!Object.is(sum([]), -0) || !Object.is(sum([-0]), -0)) throw new Error("zero");
 if (!Object.is(sum([-0, 0]), 0)) throw new Error("plus zero");
 if (!Number.isNaN(sum([Infinity, -Infinity]))) throw new Error("infinite");
 let closed = false, rejected = false;
 const values = { [Symbol.iterator]() { return this; },
   next() { return { value: "1", done: false }; },
   return() { closed = true; return {}; } };
 try { sum(values); } catch (error) { rejected = error instanceof TypeError; }
 if (!rejected || !closed) throw new Error("iterator close");
 return 43;
}
export function main() { probe(); }
''')
        sources.append(js)
        reference = ROOT / 'tests/coverage/conformance/reference.cjs'
        run('node', '--require', reference, '--input-type=module', '-e',
            f'const m=await import({str(js)!r}); if(m.probe()!==43) throw Error("probe");', env=env)
        images = []
        for index, source in enumerate(sources):
            image = work / f'{index}.zx'
            run('build/ziran-compile', 'build', source, '-o', image, env=env)
            output = run('build/zx-core', image, env=env)
            if index == 2:
                assert output.strip() == '43', output
            images.append(image)
        for image in images[2:]:
            executable = image.with_suffix('')
            run('build/ziran-compile', 'build', image, '--target', 'native',
                '-o', executable, env=env)
            run(executable, env=env)
        node = work / 'consumer.ts'
        node.write_text(f'import {{decode}} from "{ROOT}/src/zx/format.ts";\n'
                        f'import {{Runtime}} from "{ROOT}/src/platform/web/runtime.ts";\n'
                        'import fs from "node:fs";\n'
                        'for(const [index,file] of process.argv.slice(2).entries()) {\n'
                        'const p=decode(fs.readFileSync(file)); const r=new Runtime(p); await r.start();\n'
                        'if(index>=2 && r.export(p.strings[p.modules[p.root].id], "probe")()!==43) throw Error("probe");\n}\n')
        run('node', '--experimental-transform-types', node, *images, env=env)
        web = work / 'math'
        web.mkdir()
        run('build/ziran-compile', 'build', images[2], '--target', 'web',
            '-o', web / 'client', env=env)
        (work / 'math.txt').write_text('43\n')
        browser = run('node', 'tests/benchmarks/core/browser.mjs', work, 'math', env=env).strip()
    print('PASS exact sum: sanitized C99 vectors, 1005 rational-oracle cases; saved C99 and TS bridge on core/native/AOT/portable interpreter; JS reference/alias/iterator checks; Chromium ' + browser)


if __name__ == '__main__':
    main()
