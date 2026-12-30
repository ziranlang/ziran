"""Exercise adapter calls, arithmetic replay and the remaining wire guard."""
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

from object_accessors import BUILD, ROOT, inventory, run

sys.path.insert(0, str(ROOT / 'spec/zx-spec/tests'))
from intrinsic_fixtures import body


def main():
    source = Path(__file__).with_name('update-guards.js').resolve()
    expected = run('node', source)
    with TemporaryDirectory(prefix='update-guards-') as directory:
        folder = Path(directory)
        image = folder / 'updates.zx'
        run(BUILD / 'ziran-compile', 'build', source, '-o', image)
        assert any(m['id'].endswith('/javascript/operators.c')
                   for m in inventory(image)['modules'])
        assert run(BUILD / 'zx-core', image) == expected
        executable = folder / 'updates'
        run(BUILD / 'ziran-compile', 'build', image, '--target', 'native', '-o', executable)
        assert run(executable) == expected
        for selector in range(38):
            probe = folder / f'{selector}.zx'
            probe.write_bytes(body(2, 74, [selector, 0, 1]))
            result = subprocess.run([BUILD / 'zx-core', probe], capture_output=True,
                                    text=True, timeout=10)
            if selector == 17:
                assert result.returncode == 0, result.stderr
            else:
                assert result.returncode == 1 and 'retired guard selector' in result.stderr, selector
        reader = folder / 'reader.mts'
        reader.write_text(f'''
import assert from "node:assert/strict";
import fs from "node:fs";
import {{ decode }} from "{ROOT}/src/zx/format.ts";
import {{ GUARD, VALUE_BUILTIN }} from "{ROOT}/src/zx/opcodes.ts";
import {{ Runtime }} from "{ROOT}/src/platform/web/runtime.ts";
assert.deepEqual(GUARD, {{ ITER_VALUE: 17 }});
for (let id = 0; id < 38; id++) {{
  const bytes = fs.readFileSync(`{folder}/${{id}}.zx`);
  if (id === GUARD.ITER_VALUE) decode(bytes);
  else assert.throws(() => decode(bytes), /guard selector/);
}}
const program = decode(fs.readFileSync(process.argv[2]));
const update = program.functions.find(fn => program.strings[fn.name] === "update");
const builtins = update.code.filter(i => i[0] === 24).map(i => i[2]);
assert.equal(builtins.filter(id => id === VALUE_BUILTIN.VALUE_TYPE).length, 2);
// Only the explicit typeof in the return expression needs a language name.
assert.equal(builtins.filter(id => id === 19).length, 1);
await new Runtime(program).start();
''')
        assert run('node', '--experimental-transform-types', reader, image) == expected
    print('PASS Node/native/web updates, iterator replay and 38 guard selectors')


if __name__ == '__main__':
    main()
