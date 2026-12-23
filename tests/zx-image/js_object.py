#!/usr/bin/env python3
"""Saved Object adapter, realm installation and binary dependency checks."""
import argparse
from contextlib import nullcontext
import json
import os
from pathlib import Path
import tempfile

from math_sum import ROOT, run


def main(artifacts=None):
    context = nullcontext(artifacts) if artifacts else tempfile.TemporaryDirectory(prefix='zx-object-')
    with context as directory:
        work = Path(directory).resolve()
        work.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), TMPDIR=str(work), HARMONY_DESKTOP_RECOVERY='0')
        for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
            env.pop(key, None)
        image = work / 'object.zx'
        run('build/ziran-compile', 'build', ROOT / 'src/compiler/tools/object-smoke.mjs', '-o', image, env=env)
        run('build/ziran-compile', 'build', image, '--target', 'native', '-o', work / 'object-native', env=env)
        # An external binary and its importer must share the adapter instance,
        # including a writable method and the original alias captured earlier.
        package = work / 'package'
        package.mkdir(exist_ok=True)
        (package / 'javascript').symlink_to(ROOT / 'modules/javascript')
        for name, kind in (('library', 'library'), ('client', 'app')):
            folder = package / name
            folder.mkdir(exist_ok=True)
            (folder / 'zx-package.json').write_text(json.dumps({
                'format': 1, 'name': 'ziran/object-' + name, 'license': 'BSD-3-Clause',
                'dependencies': {'ziran/javascript': 'latest'},
                'entries': {'index': {'source': 'entry.mjs', 'kind': kind}}}))
        library, client = package / 'library', package / 'client'
        (library / 'entry.mjs').write_text(
            'const own=Object.hasOwn; Object.hasOwn=()=>43;\n'
            'export function original(){return own;}\n'
            'export function current(){return Object.hasOwn;}\n')
        (client / 'entry.mjs').write_text(
            'import {print} from "ziran";\n'
            'import {original,current} from "../library/library.zx";\n'
            'export function main(){\n'
            ' if(current()!==Object.hasOwn || original()===current() ||\n'
            '    !original()({key:1},"key") || Object.hasOwn({},"key")!==43)\n'
            '   throw Error("shared Object adapter");\n'
            ' print("object-package",43);\n'
            '}\n')
        saved = library / 'library.zx'
        run('build/ziran-compile', 'build', library / 'entry.mjs', '--external-packages', '-o', saved, env=env)
        linked = work / 'package.zx'
        run('build/ziran-compile', 'build', client / 'entry.mjs', '-o', linked, env=env)
        run('build/ziran-compile', 'build', linked, '--target', 'native', '-o', work / 'package-native', env=env)
        reader = ROOT / 'build/zx-reader.wasm'
        assert reader.is_file(), 'Build the production reader before this test'
        driver = work / 'driver.ts'
        driver.write_text(f'''
import {{decode}} from "{ROOT}/src/zx/format.ts";
import {{installReader}} from "{ROOT}/src/zx/reader.ts";
import {{Runtime}} from "{ROOT}/src/platform/web/runtime.ts";
import reader from "{reader}";
import image from "./object.zx";
import library from "./package/library/library.zx";
import linked from "./package.zx";
installReader(reader);
async function test() {{
  const external=decode(library);
  if(external.modules.filter(m=>external.strings[m.id]==="@external/ziran/javascript/object").length!==1)
    throw Error("missing explicit Object dependency");
  for(const [bytes,expected] of [[image,"object-adapter 43"],[linked,"object-package 43"]] as const) {{
    const program=decode(bytes), output:string[]=[];
    if(program.modules.filter(m=>program.strings[m.id].endsWith("javascript/object.c")).length!==1)
      throw Error("duplicate Object adapter");
    const runtime=new Runtime(program,{{write(text){{output.push(text)}}}});
    const constructor=runtime.builtin(144);
    for(const name of ["fromEntries","is","hasOwn"]) {{
      if(Object.hasOwn(constructor,name)) throw Error("host Object method copied: "+name);
    }}
    for(const id of [139,140,141]) {{
      let rejected=false;
      try {{ runtime.builtin(id); }} catch(error) {{ rejected=/invalid builtin/.test(String(error)); }}
      if(!rejected) throw Error("retired Object builtin accepted: "+id);
    }}
    await runtime.start();
    if(output.join("\\n").trim()!==expected) throw Error(output.join("\\n"));
  }}
  console.log(43);
}}
test().catch(error=>{{console.error(error); throw error;}});
''')
        common = ('--bundle', '--loader:.wasm=binary', '--loader:.zx=binary')
        run('node_modules/.bin/esbuild', driver, *common, '--platform=node', '--format=esm',
            '--target=node22', '--outfile=' + str(work / 'driver.mjs'), env=env)
        web = work / 'object'
        web.mkdir(exist_ok=True)
        run('node_modules/.bin/esbuild', driver, *common, '--platform=browser', '--format=iife',
            '--target=es2022', '--outfile=' + str(web / 'client.js'), env=env)
        (web / 'client.html').write_text('<!doctype html><script src="client.js"></script>')
        (work / 'object.txt').write_text('43\n')
        if artifacts:
            print('Prepared Object adapter and shared binary execution artifacts: ' + str(work))
            return
        for name, expected in (('object', 'object-adapter 43'), ('package', 'object-package 43')):
            assert run('build/zx-core', work / (name + '.zx'), env=env).strip() == expected
            assert run(work / (name + '-native'), env=env).strip() == expected
        assert run('node', work / 'driver.mjs', env=env).strip() == '43'
        print(run(ROOT / 'tools/private-display', 'node', 'tests/zx-image/js_math_browser.mjs', work, 'object', env=env).strip())
    print('PASS Object adapter: core/native/Node/Chromium, external dependency identity, retired dispatch and no copied host methods')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare', type=Path, help='build execution artifacts without running them')
    main(parser.parse_args().prepare)
