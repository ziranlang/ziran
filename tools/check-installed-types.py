#!/usr/bin/env python3
"""Run tsc with the installed packages and the project’s linked source entries."""
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import tomllib

TSC = Path(__file__).resolve().parents[1] / 'node_modules/.bin/tsc'


def main():
    config = Path(sys.argv[1]).resolve()
    project = config.parent
    if not tomllib.loads((project / 'ziran.toml').read_text()).get('dependencies'):
        return subprocess.run([TSC, '-p', config]).returncode
    installed = project / 'modules'
    stamp = installed / '.ziran-installed'
    if not stamp.is_file() or not re.fullmatch('[0-9a-f]{64}', stamp.read_text().strip()):
        raise SystemExit(f'Packages are not installed. Run ziran install in {project}.')
    # Replace the editor's source aliases entirely. Unlinked packages must be
    # checked against the installed interfaces, even in an SDK checkout.
    paths = {
        f'{owner.name}/*': [str(owner / '*.zx.d.ts'), str(owner / '*')]
        for owner in installed.iterdir() if owner.is_dir()
    }
    manifest = tomllib.loads((project / 'ziran.toml').read_text())
    lock = json.loads((project / 'ziran.lock').read_text())
    for table in ('imports', 'sources', 'dependencies'):
        if lock.get(table, {}) != manifest.get(table, {}):
            raise SystemExit(f'[{table}] changed. Run ziran update in the project.')
    local = project / 'ziran.local.toml'
    links = tomllib.loads(local.read_text()).get('links', {}) if local.is_file() else {}
    for package, record in lock['packages'].items():
        directory = installed / package
        if package in links:
            directory = (project / links[package]).resolve()
            record = json.loads((directory / 'zx-package.json').read_text())
        entries = record['entries']
        for entry, descriptor in entries.items():
            file = descriptor.get('source') or descriptor.get('interface')
            if file and file.endswith('.c'):
                # module-bindings.py names generated declarations by public entry.
                # Source snapshots and linked checkouts both ship these files.
                file = entry + '.d.ts'
            if file and file.endswith(('.ts', '.tsx')):
                declaration = directory / file
                if (package not in links and descriptor.get('interface') == file
                        and not declaration.is_file()):
                    raise SystemExit(f'Missing installed declaration {declaration}. '
                                     f'Run ziran install in {project}.')
                paths[f'{package}/{entry}'] = [str(declaration)]
        slug = package.split('/')[1]
        default = ('index' if 'index' in entries else slug if slug in entries else
                   next(iter(entries)) if len(entries) == 1 else None)
        if default and f'{package}/{default}' in paths:
            paths[package] = paths[f'{package}/{default}']
    # Package entries can import another entry of their own package. They are
    # local sources, not a self dependency or a second installed version.
    own_manifest = project / 'zx-package.json'
    if own_manifest.is_file():
        own = json.loads(own_manifest.read_text())
        for entry, descriptor in own.get('entries', {}).items():
            source = descriptor.get('source')
            if source:
                file = entry + '.d.ts' if source.endswith('.c') else source
                paths[f'{own["name"]}/{entry}'] = [str(project / file)]
    for alias, target in lock.get('imports', {}).items():
        if target not in paths:
            raise SystemExit(f'No installed declaration for {alias} ({target}).')
        paths[alias] = paths[target]
    with tempfile.TemporaryDirectory(prefix='ziran-types-') as temp:
        mapped = Path(temp) / 'tsconfig.json'
        mapped.write_text(json.dumps({'extends': str(config), 'compilerOptions': {'paths': paths}}))
        return subprocess.run([TSC, '-p', mapped]).returncode


if __name__ == '__main__':
    sys.exit(main())
