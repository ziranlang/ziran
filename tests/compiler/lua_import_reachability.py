#!/usr/bin/env python3
"""Private resolved Lua namespaces retain only observable exported members."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
DEAD = 'UNREAD_NAMESPACE_BYTES_' + 'unread export literal;' * 128
LIBRARY = r'''
#include <zx.h>
static zx_value answer(zx_value x) { return zxv_number(42); }
static zx_value unused(zx_value x) {
  const char *bytes = "DEAD";
  return zxv_number(bytes[(unsigned)zxv_as_number(x)]);
}
static void zx_module_init(void) {
  zxv_export("answer", zxv_callback(answer));
  zxv_export("unused", zxv_callback(unused));
  zxv_print(zxv_string("initialized"));
}
'''.replace('DEAD', DEAD)
CASES = {
    'unused': ('print(17)', '17\n', True),
    'member': ('print(lib.answer(0))', '42\n', True),
    'bracket': ('print(lib["answer"](0))', '42\n', True),
    'captured': ('local function f() return lib.answer(0) end; print(f())', '42\n', True),
    'published-capture': ('local function f() return lib.answer(0) end; return f', '', False),
    'missing': ('print(lib.missing)', 'nil\n', True),
    'alias': ('local alias=lib; print(alias.answer(0))', '42\n', False),
    'computed': ('local key="answer"; print(lib[key](0))', '42\n', False),
    'method': ('print(lib:answer())', '42\n', False),
    'mutation': ('lib.answer=function() return 17 end; print(lib.answer(0))', '17\n', False),
    'reassignment': ('lib={answer=function() return 18 end}; print(lib.answer(0))', '18\n', False),
    'returned': ('print(lib.answer(0)); return lib', '42\n', False),
    'passed': ('local function f(x) return x.answer(0) end; print(f(lib))', '42\n', False),
    'debug-local': ('local name,value=debug.getlocal(1,1); print(name,value.unused(0))', 'lib\t85\n', False),
    'debug-upvalue': ('local function f() return lib.answer(0) end; '
                      'local name,value=debug.getupvalue(f,1); print(name,value.unused(0))', 'lib\t85\n', False),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--case', action='append', help='Run only the named cases')
    args = parser.parse_args()
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS='1')

    def run(*args):
        return subprocess.check_output([str(x) for x in args], cwd=ROOT, env=env, timeout=180)

    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as directory:
        work = Path(directory)
        (work / 'library.c').write_text(LIBRARY)
        (work / 'library.ts').write_text(
            'import {print} from "ziran"; print("initialized"); '
            'export function answer(x: number) {return 42;} '
            'export function unused(x: number) {return ' + json.dumps(DEAD) + '.charCodeAt(x);}')
        cases = [(name, case, 'c') for name, case in CASES.items()]
        cases += [(name + '-ts', CASES[name], 'ts')
                  for name in ('unused', 'member', 'missing', 'alias', 'mutation', 'captured')]
        cases += [('foreign-reflection', ('print(lib.answer(0))', '85\n', False), 'observer.c')]
        cases += [('foreign-reflection-image', ('print(lib.answer(0))', '85\n', False), 'observer.zx')]
        cases += [('foreign-capture', ('local function f() return lib.answer(0) end; '
                                      'print(lib.answer(f))', '85\n', False), 'capture.c')]
        cases += [('dormant-capture', CASES['captured'], 'dormant.c')]
        cases += [(name, CASES['unused'], extension) for name, extension in
                  (('empty', 'empty.c'), ('statement', 'c'),
                   ('duplicate', 'c'))]
        # Binary libraries currently lose source-only publication/data ranges.
        # Keep that boundary visible; this step prunes resolved source imports.
        cases += [('unused-image', ('print(17)', '17\n', False), 'zx')]
        cases += [('nested-import', ('local function f() local lib=require("./library.c"); '
                                     'return lib.answer(0) end; print(f())', '42\n', False), 'c')]
        (work / 'library.empty.c').write_text('''
#include <zx.h>
static void zx_module_init(void) { zxv_print(zxv_string("initialized")); }
''')
        for name, (body, output, private), extension in cases:
            if args.case and name not in args.case:
                continue
            if extension in ('observer.c', 'observer.zx'):
                observer = LIBRARY.replace('return zxv_number(42);', r'''
                  for (unsigned depth = 0; depth < 32; depth++) {
                    zx_value local = zxv_frame_local(depth, 0, zxv_undefined());
                    if (!zxv_is_array(local)) { continue; }
                    if (zxv_equal(zxv_get(local, zxv_number(0)), zxv_string("lib"))) {
                      zx_value record = zxv_get(local, zxv_number(1));
                      return zxv_invoke(zxv_get(record, zxv_string("unused")), zxv_number(0));
                    }
                  }
                  return zxv_number(-1);
                ''')
                (work / 'library.observer.c').write_text(observer)
                if extension == 'observer.zx':
                    run(ROOT / 'build/ziran-compile', 'encode', work / 'library.observer.c',
                        '--sdk-from', ROOT, '-o', work / 'library.observer.zx')
                    run(ROOT / 'spec/zx-spec/build/zx01-check', work / 'library.observer.zx')
            if extension == 'capture.c':
                observer = LIBRARY.replace('return zxv_number(42);', r'''
                  for (unsigned depth = 0; depth < 32; depth++) {
                    zx_value captured = zxv_capture(x, 0);
                    if (!zxv_is_array(captured)) { break; }
                    zx_value value = zxv_get(captured, zxv_number(1));
                    if (zxv_equal(zxv_get(captured, zxv_number(0)), zxv_string("lib"))) {
                      return zxv_invoke(zxv_get(value, zxv_string("unused")), zxv_number(0));
                    }
                    /* A C bind helper holds its target in capture 0 and
                     * its bound context (the Lua closure) in capture 1. */
                    captured = zxv_capture(x, 1);
                    if (!zxv_is_array(captured)) { break; }
                    x = zxv_get(captured, zxv_number(1));
                  }
                  return zxv_number(-1);
                ''')
                (work / 'library.capture.c').write_text(observer)
            if extension == 'dormant.c':
                dormant = LIBRARY.replace('return zxv_number(bytes[(unsigned)zxv_as_number(x)]);',
                                          'return zxv_number(bytes[zxv_is_array(zxv_capture(x, 0))]);')
                (work / 'library.dormant.c').write_text(dormant)
            source = work / 'main.lua'
            prefix = f'local lib=require("./library.{extension}"); '
            if name == 'statement':
                prefix = 'require("./library.c"); '
            elif name == 'duplicate':
                prefix += 'local other=require("./library.c"); '
            elif name == 'nested-import':
                prefix = ''
            elif name == 'unused-image':
                run(ROOT / 'build/ziran-compile', 'encode', work / 'library.c',
                    '--sdk-from', ROOT, '-o', work / 'library.zx')
                run(ROOT / 'spec/zx-spec/build/zx01-check', work / 'library.zx')
            source.write_text(prefix + body + '\n')
            image = ROOT / 'build' / f'lua-import-{name}.zx'
            run(ROOT / 'build/ziran-compile', 'encode', source, '--sdk-from', ROOT, '-o', image)
            run(ROOT / 'spec/zx-spec/build/zx01-check', image)
            graph = json.loads(run(ROOT / 'build/ziran-compile', 'inspect', image, '--graph'))['graph']
            names = {function['name'] for function in graph['functions']}
            assert ('unused' not in names) == private, (name, 'unexpected unused export reachability')
            assert (DEAD.encode() not in image.read_bytes()) == private, name
            if name in ('unused', 'unused-ts', 'missing', 'missing-ts', 'empty',
                        'statement', 'duplicate'):
                assert 'answer' not in names, (name, 'unused answer retained')
            expected = ('initialized\n' + output).encode()
            assert run(ROOT / 'build/ziran-run', image) == expected, name
            native = image.with_suffix('.native')
            run(ROOT / 'build/ziran-compile', 'build', image, '--target', 'native', '-o', native)
            assert run(native) == expected, name
            print(f'PASS {name}: {image.stat().st_size} bytes; saved/native; initializer preserved', flush=True)


if __name__ == '__main__':
    main()
