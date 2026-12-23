#!/usr/bin/env python3
"""Explicit local-package integration of the unpublished JS adapter."""
import argparse
from contextlib import nullcontext
import json
import os
from pathlib import Path
import tempfile

from math_sum import ROOT, run


def main(artifacts=None):
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache')) / 'ziran/tests'
    cache.mkdir(parents=True, exist_ok=True)
    context = nullcontext(artifacts) if artifacts else tempfile.TemporaryDirectory(prefix='js-math-packages-', dir=cache)
    with context as directory:
        work = Path(directory).resolve()
        work.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ, TMPDIR=str(work), ZIRAN_ROOT=str(ROOT))
        # The ordinary package-checkout sibling convention, not an SDK import
        # exemption. These test manifests declare the real local dependency.
        (work / 'javascript').symlink_to(ROOT / 'modules/javascript', target_is_directory=True)
        library = work / 'library'
        client = work / 'client'
        for name, root, kind in [('library', library, 'library'), ('client', client, 'app')]:
            root.mkdir(exist_ok=True)
            (root / 'zx-package.json').write_text(json.dumps({
                'format': 1, 'name': 'ziran/math-conformance-' + name,
                'license': 'BSD-3-Clause',
                'dependencies': {'ziran/javascript': 'latest'},
                'entries': {'index': {'source': 'entry.mjs', 'kind': kind}},
            }))
        (library / 'entry.mjs').write_text(
            'const original = Math.sumPrecise;\n'
            'const replacement = function(){ return 43; };\n'
            'Math.sumPrecise = replacement;\n'
            'export function first(){ return original; }\n'
            'export function current(){ return Math.sumPrecise; }\n')
        saved = library / 'library.zx'
        run('build/ziran-compile', 'build', library / 'entry.mjs',
            '--external-packages', '-o', saved, env=env)
        (client / 'entry.mjs').write_text(
            'import {first,current} from "../library/library.zx";\n'
            'import {createSumPrecise} from "ziran/javascript/math";\n'
            'import {print} from "ziran";\n'
            'export function probe(){\n'
            ' if(current() !== Math.sumPrecise || first() === current()) throw Error("identity");\n'
            ' if(Math.sumPrecise([1,2]) !== 43) throw Error("reinstalled");\n'
            ' if(first()([1e16,1,-1e16]) !== 1) throw Error("original");\n'
            ' if(createSumPrecise(Symbol.iterator)([1,42]) !== 43) throw Error("factory");\n'
            ' return 43; }\n'
            'export function main(){print(probe());}\n')
        linked = client / 'linked.zx'
        run('build/ziran-compile', 'build', client / 'entry.mjs', '-o', linked, env=env)
        native = client / 'native'
        run('build/ziran-compile', 'build', linked, '--target', 'native', '-o', native, env=env)
        assert (ROOT / 'build/zx-reader.wasm').exists(), \
            'Build the current production reader before this test'
        node = work / 'consumer.ts'
        node.write_text(f'import {{decode}} from "{ROOT}/src/zx/format.ts";\n'
                        f'import {{installReader}} from "{ROOT}/src/zx/reader.ts";\n'
                        f'import reader from "{ROOT}/build/zx-reader.wasm";\n'
                        f'import {{Runtime}} from "{ROOT}/src/platform/web/runtime.ts";\n'
                        'import fs from "node:fs";\n'
                        'installReader(reader);\n'
                        'const library=decode(fs.readFileSync(process.argv[2]));\n'
                        'if(library.modules.filter(m=>library.strings[m.id]==="@external/ziran/javascript/math").length!==1) throw Error("external dependency");\n'
                        'const p=decode(fs.readFileSync(process.argv[3]));\n'
                        'if(p.modules.filter(m=>p.strings[m.id]==="package://ziran/javascript/math.c").length!==1) throw Error("shared adapter");\n'
                        'const r=new Runtime(p); await r.start();\n'
                        'if(r.export(p.strings[p.modules[p.root].id],"probe")()!==43) throw Error("probe");\n')
        bundle = work / 'consumer.mjs'
        run('node_modules/.bin/esbuild', node, '--bundle', '--platform=node', '--format=esm', '--target=node22', '--loader:.wasm=binary', '--outfile=' + str(bundle), env=env)
        if artifacts:
            print('Prepared explicit local-package Math execution artifacts: ' + str(work))
            return
        assert run('build/zx-core', linked, env=env).strip() == '43'
        assert run(native, env=env).strip() == '43'
        run('node', bundle, saved, linked, env=env)
    print('PASS explicit JS package dependency: external library/reimport, one shared adapter, preserved replacement/aliases; core/native AOT/Node')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare', type=Path, help='build persistent execution artifacts without running them')
    main(parser.parse_args().prepare)
