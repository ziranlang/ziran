#!/usr/bin/env python3
"""Callable properties cross saved-image boundaries without declaration files."""
import ast
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'


def main():
    with tempfile.TemporaryDirectory(prefix='ziran-callable-properties-') as temporary:
        work = Path(temporary)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), TMPDIR=temporary)

        def compile(source, name):
            image = work / name
            subprocess.run([COMPILER, 'build', source, '-o', image],
                           cwd=ROOT, env=env, check=True, timeout=120)
            return image

        library = work / 'factory.ts'
        library.write_text('''
export const factory = ((n: number) => n + 2) as
  ((n: number) => number) & { factor: number; next: (n: number) => number };
factory.factor = 3;
factory.next = (n: number) => n + 1;
''')
        saved = compile(library, 'factory.zx')
        # Generated views must retain the callable and its attached members.
        declaration = Path(str(saved) + '.d.ts').read_text()
        assert 'factor: number' in declaration and 'next:' in declaration, declaration
        stub = Path(str(saved) + '.pyi').read_text()
        assert 'Protocol' in stub and 'factor: float' in stub and '__call__' in stub, stub
        ast.parse(stub)
        library.unlink()
        for suffix in ('.d.ts', '.h', '.pyi', '.lua'):
            Path(str(saved) + suffix).unlink(missing_ok=True)

        facade = work / 'facade.ts'
        facade.write_text('export { factory } from "./factory.zx";\n')
        forwarded = compile(facade, 'facade.zx')
        facade.unlink()
        for suffix in ('.d.ts', '.h', '.pyi', '.lua'):
            Path(str(forwarded) + suffix).unlink(missing_ok=True)

        client = work / 'main.ts'
        client.write_text('''
import { factory } from "./facade.zx";
import { print } from "ziran";
export function main() {
  factory.factor = 4;
  print(factory(4), factory.factor, factory.next(4));
}
''')
        image = compile(client, 'main.zx')
        actual = subprocess.check_output([ROOT / 'build/ziran-run', image],
                                         cwd=ROOT, env=env, text=True, timeout=30)
        assert actual == '6 4 5\n', actual

        invalid = {
            'argument': ('factory("bad");', 'TS2345'),
            'missing': ('factory.absent;', 'TS2339'),
            'write': ('factory.factor = "bad";', 'TS2322'),
        }
        for name, (body, diagnostic) in invalid.items():
            client.write_text('import { factory } from "./facade.zx";\n' + body)
            result = subprocess.run([COMPILER, 'source', client, '-o', work / 'bad.zx'],
                                    cwd=ROOT, env=env, capture_output=True, text=True,
                                    timeout=60)
            assert result.returncode > 0 and diagnostic in result.stderr, (name, result.stderr)
    print('PASS callable properties: saved TypeScript callable, re-export, no declaration files, typed negatives')


if __name__ == '__main__':
    main()
