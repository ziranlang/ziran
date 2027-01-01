#!/usr/bin/env python3
"""Generate editor declarations for public C entries from the compiler's export table."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


# Git ignores the modules, which are repositories of their own, but Prettier formats them.
PRETTIER = [ROOT / 'node_modules/.bin/prettier', '--ignore-path', ROOT / '.prettierignore', '--stdin-filepath']


def bindings(directory):
    package = json.loads((directory / 'zx-package.json').read_text())
    for name, entry in package['entries'].items():
        source = directory / entry['source']
        if source.suffix != '.c':
            continue
        target = directory / (name + '.d.ts')
        raw = subprocess.check_output([ROOT / 'ziran', 'bindings', source], cwd=ROOT)
        # Use the source formatter's declaration spacing before Prettier so a
        # generated interface also passes format:check without manual edits.
        with tempfile.TemporaryDirectory(prefix='ziran-bindings-') as temporary:
            draft = Path(temporary) / target.name
            draft.write_bytes(subprocess.check_output(
                [*PRETTIER, target], cwd=ROOT, input=raw))
            subprocess.run(['node', ROOT / 'tools/expand-control-flow.mjs', draft],
                           cwd=ROOT, check=True)
            raw = draft.read_bytes()
        formatted = subprocess.check_output([*PRETTIER, target], cwd=ROOT, input=raw)
        yield target, formatted


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directories', nargs='*', type=Path)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    directories = args.directories or sorted(p.parent for p in (ROOT / 'modules').glob('*/zx-package.json'))
    changed = []
    count = 0
    for directory in directories:
        for target, contents in bindings(directory.resolve()):
            count += 1
            if target.exists() and target.read_bytes() == contents:
                continue
            if args.check:
                changed.append(str(target))
            else:
                target.write_bytes(contents)
                print(target)
    if changed:
        raise SystemExit('Stale C declarations. Run npm run bindings to update\n' + '\n'.join(changed))
    print(f'{count} C module interfaces checked')


if __name__ == '__main__':
    main()
