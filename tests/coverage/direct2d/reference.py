"""Direct2D and DirectWrite reference observations and inventory.

The inventory lists every method each Direct2D 1.0 and DirectWrite 1.0 C
interface declares, plus the exported functions, from the MinGW-w64 14.0.0
headers. The reference is cases.c compiled against system Direct2D on Windows;
its output is recorded in reference.txt and pinned by SHA-256 in the
inventory, so measurement does not need Windows.

  reference.py                      print the pinned observations
  reference.py --record [--cc GCC]  Windows only: rebuild and record them
  reference.py --refresh INCLUDE    rebuild the inventory from MinGW headers
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
INVENTORY = HERE / 'inventory.json'
OBSERVED = HERE / 'reference.txt'
MINGW = '14.0.0'
TREE = f'https://github.com/mingw-w64/mingw-w64/blob/v{MINGW}/mingw-w64-headers/include'
HEADERS = {
    'd2d1.h': ('d2d1', f'{TREE}/d2d1.h'),
    'dwrite.h': ('dwrite', f'{TREE}/dwrite.idl'),
}
DOCS = 'https://learn.microsoft.com/windows/win32/api'


def digest(data):
    """SHA-256 of DATA with LF line endings, so CRLF checkouts verify too."""
    return hashlib.sha256(data.replace(b'\r\n', b'\n')).hexdigest()


def methods(text):
    """Own methods of each C interface: (interface, method) in header order."""
    found = []
    for match in re.finditer(r'typedef struct (I\w+)Vtbl \{(.*?)\} \1Vtbl;', text, re.S):
        interface, body = match[1], match[2]
        marker = f'/*** {interface} methods ***/'
        if marker in body:  # widl: inherited methods come first
            body = body.split(marker, 1)[1]
        for name in re.findall(r'STDMETHOD_?\((?:[^,()]*,\s*)?(\w+)\)|\*(\w+)\)\s*\(', body):
            name = name[0] or name[1]
            found.append((interface, name))
    return found


def inventory(include):
    features, sources = [], []
    for header, (module, url) in HEADERS.items():
        data = (include / header).read_bytes()
        text = data.decode('latin-1')
        sources.append(dict(name=f'MinGW-w64 {header}', version=MINGW, url=url,
                            sha256=digest(data), license='Declarations only; no source copied'))
        for name in re.findall(r'WINAPI ((?:D2D1|DWrite)\w+)\s*\(', text):
            features.append(dict(id=name, category='functions', name=name,
                                 url=f'{DOCS}/{module}/nf-{module}-{name.lower()}'))
        for interface, name in methods(text):
            features.append(dict(id=f'{interface}_{name}', category=interface,
                                 name=f'{interface}::{name}',
                                 url=f'{DOCS}/{module}/nn-{module}-{interface.lower()}'))
    ids = [row['id'] for row in features]
    if len(set(ids)) != len(ids):
        raise ValueError('Duplicate Direct2D inventory entries')
    observed = OBSERVED.read_bytes() if OBSERVED.exists() else b''
    sources.append(dict(name='Windows Direct2D observations', version=windows_version(),
                        url='https://git.waozi.xyz/ziran/ziran/src/branch/master/'
                            'tests/coverage/direct2d/reference.txt',
                        sha256=digest(observed), license='BSD-3-Clause'))
    return {'$schema': '../inventory.schema.json', 'suite': 'direct2d', 'sources': sources,
            'features': features, 'excluded': []}


def windows_version():
    if INVENTORY.exists():
        for source in json.loads(INVENTORY.read_text())['sources']:
            if source['name'] == 'Windows Direct2D observations':
                return source['version']
    return platform.version()


def record(cc):
    if os.name != 'nt':
        raise SystemExit('Recording needs Windows and its system Direct2D')
    with tempfile.TemporaryDirectory() as scratch:
        program = Path(scratch) / 'cases.exe'
        subprocess.run([cc, '-std=c99', '-O2', '-Wall', '-Wextra', '-Wno-missing-braces',
                        '-include', str(ROOT / 'modules/direct2d/system.h'),
                        str(HERE / 'cases.c'), '-o', str(program), '-ld2d1', '-ldwrite',
                        '-lwindowscodecs', '-lole32', '-luuid'], check=True)
        output = subprocess.run([str(program)], check=True, capture_output=True).stdout
    OBSERVED.write_bytes(output.replace(b'\r\n', b'\n'))
    pinned = json.loads(INVENTORY.read_text())
    for source in pinned['sources']:
        if source['name'] == 'Windows Direct2D observations':
            source['sha256'] = digest(OBSERVED.read_bytes())
            source['version'] = platform.version()
    INVENTORY.write_text(json.dumps(pinned, indent=2) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--record', action='store_true')
    parser.add_argument('--cc', default='gcc')
    parser.add_argument('--refresh', type=Path, metavar='INCLUDE')
    args = parser.parse_args()
    if args.refresh:
        INVENTORY.write_text(json.dumps(inventory(args.refresh), indent=2) + '\n')
        return
    if args.record:
        record(args.cc)
        return
    pinned = json.loads(INVENTORY.read_text())
    expected = next(source['sha256'] for source in pinned['sources']
                    if source['name'] == 'Windows Direct2D observations')
    data = OBSERVED.read_bytes()
    if digest(data) != expected:
        raise ValueError('reference.txt differs from its pinned SHA-256')
    print(data.decode().replace('\r\n', '\n'), end='')


if __name__ == '__main__':
    main()
