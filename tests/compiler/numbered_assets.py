#!/usr/bin/env python3
"""A file that the project declares as a number is imported as its asset number."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = '''import { print } from "ziran";
import { Image } from "ziran/react/native";
import icon from "./icon.png";
export function main() {
  const id: ID = icon;
  const uri: string = Image.resolveAssetSource(id).uri;
  print(typeof id, uri.length > 0, Image.resolveAssetSource(id).uri === uri);
}
'''
DECLARATION = '''declare module "*.svg" {
  const source: string;
  export default source;
}
declare module "*.png" {
  const source: number;
  export default source;
}
'''


def main():
    env = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}
    with tempfile.TemporaryDirectory() as folder:
        app = Path(folder)
        source = app / 'src/main.ts'
        source.parent.mkdir()
        (app / 'package.json').write_text('{}')
        (app / 'src/icon.png').write_bytes((ROOT / 'examples/counter/icon.png').read_bytes())

        def run(command, kind):
            source.write_text(SOURCE.replace('ID', kind))
            return subprocess.run([str(ROOT / 'build/ziran-compile'), command, str(source)],
                                  env=env, capture_output=True, text=True)

        # Without a declaration the import stays a resource.
        assert 'TS2322:' in run('check', 'number').stderr
        (app / 'globals.d.ts').write_text(DECLARATION)
        result = run('run', 'number')
        assert result.stdout.split() == ['number', 'true', 'true'], result
        assert 'TS2322:' in run('check', 'string').stderr
    print('Numbered assets passed.')


if __name__ == '__main__':
    main()
