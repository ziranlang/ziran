#!/usr/bin/env python3
"""Check SDK examples that import ZX sources directly, before packaging."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
EXAMPLES = ROOT / 'examples/module-libraries'


def declarations():
    # module-bindings.py generates by public entry, while example imports use
    # source paths. Keep each declaration's original relative import context.
    for manifest in sorted((ROOT / 'modules').glob('*/zx-package.json')):
        entries = json.loads(manifest.read_text())['entries']
        for name, entry in entries.items():
            source = manifest.parent / entry['source']
            if source.suffix == '.c':
                yield source, (manifest.parent / (name + '.d.ts')).read_text()

    # These translation units are linked for their side effects by gltf.ts.
    for source in ('gltf.c', 'json.c'):
        yield ROOT / 'modules/gltf' / source, 'export {};'

    # Fixture helpers use the same typed C99 exports as public module entries.
    for relative in ('examples/python-libs/values.c',
                     'examples/module-libraries/callbacks.c'):
        source = ROOT / relative
        text = subprocess.check_output(
            [ROOT / 'ziran', 'bindings', source], cwd=ROOT, text=True)
        yield source, text

    # Foreign entry signatures from examples/module-libraries/generate.py.
    # Restrict them to the exact generated hosts, leaving other imports alone.
    hosts = {
        'c99': ('main.c', 'export function main(): number;'),
        'java': ('Main.java', 'export function main(args: string[]): void;'),
        'python': ('main.py', 'export function runExample(): void;'),
        'lua': ('main.lua', 'declare const api: { runExample(): void }; export default api;'),
    }
    for lang, (filename, signature) in hosts.items():
        for host in (EXAMPLES / 'entries').glob(f'*/host-{lang}.ts'):
            yield host.parent / filename, signature


def packages():
    """Where the bare name of each package leads: to the entry of the same name."""
    paths = {'ziran/*': [str(ROOT / 'modules/*')]}
    for manifest in sorted((ROOT / 'modules').glob('*/zx-package.json')):
        package = json.loads(manifest.read_text())
        name = package['name'].removeprefix('ziran/')
        types = manifest.parent / f'{name}.d.ts'
        if 'index' not in package['entries'] and name in package['entries'] and types.is_file():
            paths[package['name']] = [str(types)]
    return paths


def main():
    # TypeScript's rootDirs overlays only the missing source-name declarations.
    # Checked-in declarations beside a source keep their usual precedence.
    with tempfile.TemporaryDirectory(prefix='ziran-source-types-') as directory:
        overlay = Path(directory)
        for source, text in declarations():
            if not source.is_file():
                raise SystemExit(f'Missing ZX source: {source}')
            target = overlay / source.relative_to(ROOT).with_suffix(source.suffix + '.d.ts')
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(text)
        config = overlay / 'tsconfig.json'
        config.write_text(json.dumps({
            'extends': str(ROOT / 'tsconfig.json'),
            'compilerOptions': {'rootDirs': [str(ROOT), directory], 'paths': packages()},
        }))
        return subprocess.run([ROOT / 'node_modules/.bin/tsc', '-p', config]).returncode


if __name__ == '__main__':
    sys.exit(main())
