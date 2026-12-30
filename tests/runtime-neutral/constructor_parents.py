"""Compare JavaScript constructor descriptors across saved-image readers."""
from pathlib import Path
from tempfile import TemporaryDirectory

from object_accessors import BUILD, ROOT, inventory, run


def main():
    source = Path(__file__).with_name('constructor-parents.js').resolve()
    expected = run('node', source)
    with TemporaryDirectory(prefix='constructor-parents-') as directory:
        folder = Path(directory)
        image = folder / 'parents.zx'
        run(BUILD / 'ziran-compile', 'build', source, '-o', image)
        assert any(m['id'].endswith('/javascript/parents.c')
                   for m in inventory(image)['modules'])
        reader = folder / 'reader.mts'
        reader.write_text(f'''
import fs from "node:fs";
import {{decode}} from "{ROOT}/src/zx/format.ts";
import {{Runtime}} from "{ROOT}/src/platform/web/runtime.ts";
await new Runtime(decode(fs.readFileSync(process.argv[2]))).start();
''')
        executable = folder / 'parents'
        run(BUILD / 'ziran-compile', 'build', image, '--target', 'native', '-o', executable)
        for command in [(BUILD / 'zx-core', image), (executable,),
                        ('node', '--experimental-transform-types', reader, image)]:
            actual = run(*command)
            assert actual == expected, (command, actual, expected)
    print('PASS constructor descriptors on Node, core, native and web')


if __name__ == '__main__':
    main()
