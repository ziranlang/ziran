#!/usr/bin/env python3
"""Export exact canonical sources without creating a repository or building SDK artifacts."""

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath


def relative(value):
    path = PurePosixPath(value)
    if path.is_absolute() or not path.parts or '..' in path.parts or str(path) != value:
        raise ValueError(f'noncanonical relative path: {value!r}')
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', required=True, type=Path,
                        help='new or empty durable directory outside the SDK checkout')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    manifest_path = root / 'spec/standalone/manifest.json'
    manifest = json.loads(manifest_path.read_text())
    if manifest['format'] != 1:
        raise ValueError('unsupported source manifest format')
    output = args.output.resolve()
    if output == root or root in output.parents or output in root.parents:
        raise ValueError('export must be outside the SDK checkout and its ancestors')
    if output.exists() and (not output.is_dir() or any(output.iterdir())):
        raise ValueError('export destination must be new or empty')
    entries, destinations, snapshot = [], set(), {}
    for source, target in sorted(manifest['files'].items()):
        source_path, target_path = relative(source), relative(target)
        if target in destinations or target == 'SOURCE-INVENTORY.json':
            raise ValueError(f'duplicate or reserved destination: {target}')
        destinations.add(target)
        path = (root / source_path).resolve(strict=True)
        if root not in path.parents or path.is_symlink() or not path.is_file():
            raise ValueError(f'source must be a regular checkout file: {source}')
        content = path.read_bytes()
        snapshot[source] = content
        entries.append({'source': source, 'path': str(target_path),
                        'bytes': len(content), 'sha256': hashlib.sha256(content).hexdigest()})
    # Catch concurrent edits before publishing a package assembled from those inputs.
    for source, content in snapshot.items():
        if (root / source).read_bytes() != content:
            raise RuntimeError(f'source changed during export: {source}')
    output.mkdir(parents=True, exist_ok=True)
    for entry in entries:
        path = output / entry['path']
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(snapshot[entry['source']])
        path.chmod(0o644)
    inventory = {'format': 1, 'name': manifest['name'], 'files': entries}
    encoded = (json.dumps(inventory, indent=2, sort_keys=True) + '\n').encode()
    (output / 'SOURCE-INVENTORY.json').write_bytes(encoded)
    print(json.dumps({'directory': str(output), 'files': len(entries),
                      'inventory_sha256': hashlib.sha256(encoded).hexdigest()}, sort_keys=True))


if __name__ == '__main__':
    main()
