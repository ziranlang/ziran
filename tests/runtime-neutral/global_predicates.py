"""Check adapter selection and compare a saved image with Node on both readers."""
from pathlib import Path
from tempfile import TemporaryDirectory

from object_accessors import BUILD, ROOT, inventory, run


def main():
    source = ROOT / 'tests/zx-image/global-numbers.js'
    expected = run('node', source)
    with TemporaryDirectory(prefix='global-predicates-') as directory:
        image = Path(directory) / 'predicates.zx'
        for entry, count in [(ROOT / 'examples/greetings/main.ts', 0), (source, 1)]:
            run(BUILD / 'ziran-compile', 'build', entry, '-o', image)
            modules = inventory(image)['modules']
            assert sum(m['id'].endswith('/javascript/number-predicates.c')
                       for m in modules) == count, entry
        assert run(BUILD / 'zx-core', image) == expected
        reader = Path(directory) / 'reader.mts'
        reader.write_text(f'''
import assert from "node:assert/strict";
import fs from "node:fs";
import {{ decode }} from "{ROOT}/src/zx/format.ts";
import {{ Runtime }} from "{ROOT}/src/platform/web/runtime.ts";
import {{ browserBuiltin }} from "{ROOT}/src/platform/web/operations.ts";
const runtime = new Runtime(decode(fs.readFileSync(process.argv[2])));
for (const id of [178, 179]) {{
  assert.equal(browserBuiltin(id), false);
  assert.throws(() => runtime.builtin(id), /invalid builtin/);
}}
await runtime.start();
''')
        assert run('node', '--experimental-transform-types', reader, image) == expected
    print('PASS global predicates on Node, native core and web, adapter selection and retired IDs')


if __name__ == '__main__':
    main()
