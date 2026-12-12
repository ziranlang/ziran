#!/usr/bin/env python3
"""Run tsc with the installed snapshot and the project’s linked source entries."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import tomllib


def main():
    config = Path(sys.argv[1]).resolve()
    project = config.parent
    cache = Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache')
    key = hashlib.sha256(os.fsencode(project)).hexdigest()
    stamp = (project / 'modules/.ziran-installed').read_text().strip()
    if not re.fullmatch('[0-9a-f]{64}', stamp):
        raise SystemExit('Invalid package stamp. Run ziran install in the project.')
    snapshot = cache / 'ziran/projects' / key / 'packages' / stamp
    if not snapshot.is_dir():
        raise SystemExit('Package declarations missing. Run ziran install in the project.')
    # Retain explicit local source mappings and the parent's include/exclude rules.
    paths = json.loads(config.read_text())['compilerOptions']['paths']
    for name, entries in paths.items():
        paths[name] = [str(snapshot / path.removeprefix('./modules/'))
                       if path.startswith('./modules/') else str((project / path).resolve())
                       for path in entries]
    # Development builds resolve linked entries before consulting the snapshot.
    # Use the package manifest, since public names can differ from source paths.
    local = project / 'ziran.local.toml'
    if local.is_file():
        for package, root in tomllib.loads(local.read_text()).get('links', {}).items():
            directory = (project / root).resolve()
            manifest = json.loads((directory / 'zx-package.json').read_text())
            for entry, descriptor in manifest['entries'].items():
                source = directory / descriptor['source']
                if source.suffix in ('.ts', '.tsx'):
                    paths.setdefault(f'{package}/{entry}', [str(source)])
    with tempfile.TemporaryDirectory(prefix='ziran-types-') as temp:
        mapped = Path(temp) / 'tsconfig.json'
        mapped.write_text(json.dumps({'extends': str(config), 'compilerOptions': {'paths': paths}}))
        return subprocess.run(['tsc', '-p', mapped]).returncode


if __name__ == '__main__':
    sys.exit(main())
