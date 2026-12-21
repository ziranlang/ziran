#!/usr/bin/env python3
"""Saved-image checks of the portable ECMAScript Math adapter."""
import argparse
from contextlib import nullcontext
import os
from pathlib import Path
import subprocess
import tempfile

from math_sum import ROOT, run


def main(artifacts=None):
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache'))
    scratch = cache / 'ziran/tests/js-math'
    scratch.mkdir(parents=True, exist_ok=True)
    context = nullcontext(artifacts) if artifacts else tempfile.TemporaryDirectory(dir=scratch)
    with context as directory:
        work = Path(directory).resolve()
        work.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ, TMPDIR=str(work), ZIRAN_ROOT=str(ROOT))
        for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
            env.pop(name, None)
        env['HARMONY_DESKTOP_RECOVERY'] = '0'
        declarations = {
            'unary': 'Math.abs("43");',
            'binary': 'Math.pow(1);',
            'variadic': 'Math.max(1, "43");',
            'random': 'Math.random(1);',
            'iterable': 'Math.sumPrecise(["43"]);',
            'constant': 'Math.PI = 3;',
            'result': 'const value: string = Math.abs(43);',
        }
        for name, source in declarations.items():
            fixture = work / ('invalid-' + name + '.ts')
            fixture.write_text(source + '\n')
            checked = subprocess.run(
                [str(ROOT / 'build/ziran-compile'), 'build', str(fixture),
                 '-o', str(work / ('invalid-' + name + '.zx'))],
                cwd=ROOT, env=env, capture_output=True, text=True, timeout=60)
            assert checked.returncode and 'TS' in checked.stderr, (name, checked.stdout, checked.stderr)
        image = work / 'math.zx'
        run('build/ziran-compile', 'build', 'tests/zx-image/js-math-consumer.ts', '-o', image, env=env)
        scalar = work / 'scalars.zx'
        run('build/ziran-compile', 'build', 'tests/zx-image/math-scalars.c', '-o', scalar, env=env)
        # The portable libm compiled by the Ziran C frontend must match the
        # host-compiled engine bit for bit, on the core and script runtimes.
        libm = work / 'libm.zx'
        run('build/ziran-compile', 'build', 'modules/math/tests/libm.c', '-o', libm, env=env)
        executable = work / 'math-native'
        run('build/ziran-compile', 'build', image, '--target', 'native', '-o', executable, env=env)
        assert (ROOT / 'build/zx-reader.wasm').exists(), \
            'Build the current production reader before this test'
        node = work / 'consumer.ts'
        node.write_text(f'''import {{decode}} from "{ROOT}/src/zx/format.ts";
import {{installReader}} from "{ROOT}/src/zx/reader.ts";
import reader from "{ROOT}/build/zx-reader.wasm";
import {{Runtime}} from "{ROOT}/src/platform/web/runtime.ts";
import {{VALUE_BUILTIN}} from "{ROOT}/src/zx/opcodes.ts";
import fs from "node:fs";
installReader(reader);
const bytes=fs.readFileSync(process.argv[2]);
for(const host of [undefined, ()=>{{throw Error("HOST SUM MUST NOT RUN")}}]) {{
 Object.defineProperty(Math,"sumPrecise",{{value:host,writable:true,configurable:true}});
 for(let realm=0;realm<2;realm++) {{
  const p=decode(bytes); const r=new Runtime(p); await r.start();
  if(r.export(p.strings[p.modules[p.root].id],"probe")()!==43) throw Error("probe");
  const same=r.builtin(VALUE_BUILTIN.SAME_VALUE);
  if(same()!==0 || same(undefined)!==0 || same(undefined,undefined)!==1 || same(1,1,1)!==0) throw Error("raw arity");
  const getRandomValues=crypto.getRandomValues;
  try {{
   for(const [high,low,expected] of [[0,0,0],[0x80000000,0,0.5],[0xffffffff,0xffffffff,1-2**-53]]) {{
    crypto.getRandomValues=words=>{{
     if(!(words instanceof Uint32Array) || words.length!==2) throw Error("entropy width");
     words.set([low,high]); return words;
    }};
    if(r.builtin(78)()!==expected) throw Error("random primitive rounding");
   }}
  }} finally {{crypto.getRandomValues=getRandomValues;}}
  for(const [id,args] of [[78,[1]],[8,[]],[8,["1"]],[38,[1]],[30,["0"]]]) {{
   let rejected=false; try {{r.builtin(id)(...args)}} catch {{rejected=true}}
   if(!rejected) throw Error("numeric primitive accepted invalid arguments");
  }}
 }}
}}
if(process.argv[3]) {{
 const p=decode(fs.readFileSync(process.argv[3])); const r=new Runtime(p); await r.start();
}}
if(process.argv[4]) {{
 const out=[]; const p=decode(fs.readFileSync(process.argv[4]));
 await new Runtime(p,{{write:text=>out.push(text)}}).start();
 if(!out.join("").includes("PASS portable libm")) throw Error("script runtime libm: "+out.join(""));
}}
console.log("PASS Math adapter realms and typed numeric ABI");
''')
        bundle = work / 'consumer.mjs'
        run('node_modules/.bin/esbuild', node, '--bundle', '--platform=node', '--format=esm', '--target=node22', '--loader:.wasm=binary', '--outfile=' + str(bundle), env=env)
        web = work / 'math'
        web.mkdir(exist_ok=True)
        run('build/ziran-compile', 'build', image, '--target', 'web', '-o', web / 'client', env=env)
        (work / 'math.txt').write_text('43\n')
        empty = work / 'empty.mjs'
        empty.write_text('import {print} from "ziran"; export function main(){print(43);}\n')
        run('build/ziran-compile', 'build', empty, '-o', work / 'empty.zx', env=env)
        if artifacts:
            print('Prepared fresh Math images, native executable and bundled web/Node artifacts: ' + str(work))
            return
        assert run('build/zx-core', image, env=env).strip() == '43'
        assert run('build/zx-core', scalar, env=env).strip() == '43'
        assert run('build/zx-core', libm, env=env).strip() == 'PASS portable libm: 22 functions, exact bits'
        assert run(executable, env=env).strip() == '43'
        run('node', bundle, image, scalar, libm, env=env)
        browser = run('node', 'tests/zx-image/js_math_browser.mjs', work, 'math', env=env).strip()
        assert run('build/zx-core', work / 'empty.zx', env=env).strip() == '43'
    print('PASS portable JS Math: conversions/defaults/metadata/receivers, exact sum/iterator errors/limit; TS declarations; core/native AOT/Node fresh realms; Chromium ' + browser)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare', type=Path, help='build persistent execution artifacts without running them')
    main(parser.parse_args().prepare)
