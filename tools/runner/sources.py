"""Source-only provider sets for the two standalone desktop builds.

sources.py [--packages] TARGET MANIFEST... prints the C files, or the pkg-config
packages that they need.
"""
import json
from pathlib import Path
import sys

# make and sh read this list, also on Windows.
sys.stdout.reconfigure(newline="\n")
packages = sys.argv[1] == '--packages'
name, *manifests = sys.argv[1 + packages:]
for manifest in map(Path, manifests):
    descriptor = json.loads(manifest.read_text())
    target = descriptor.get(name, {})
    for section in (descriptor, target, target.get('load', {})):
        if packages:
            print(*section.get('packages', []))
            continue
        for source in section.get('sources', []):
            print((manifest.parent / source).as_posix())
        for package in section.get('compilerPackages', []):
            if not package.isidentifier():
                raise ValueError('invalid compiler package')
            compiler = Path('src/compiler')
            inventory = compiler / 'frontends' / package / 'runtime-package.json'
            for source in json.loads(inventory.read_text())['sources']:
                print((compiler / source).as_posix())
