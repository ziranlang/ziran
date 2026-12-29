"""Direct2D and DirectWrite reference observations and inventory.

The inventory lists every method each Direct2D 1.0 and DirectWrite 1.0 C
interface declares, plus exported functions, public types, fields and constants, from the MinGW-w64 14.0.0
headers. The reference is cases.c compiled against system Direct2D on Windows;
its output is recorded in reference.txt and pinned by SHA-256 in the
inventory, so measurement does not need Windows. state.c and bitmap.c are separately compiled
with MinGW -include modules/direct2d/system.h and the same link flags, then run
on a private display under Wine 10.0. declarations.c uses the exact pinned headers with
-I INCLUDE and -DULONGLONG_MAX=ULLONG_MAX (MinGW's spelling for the 64-bit
maximum used by D2D1_INVALID_TAG). The *-wine.txt files hold these results.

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
    'd2d1.h': ('d2d1', 'Public domain',
               '377dd7641999e45d1925f961aa7dd9e7663acc5d58114d2a854b1f1eeefcf921'),
    'dwrite.h': ('dwrite', 'Generated from dwrite.idl (LGPL-2.1-or-later)',
                 'b2463b97f4cdd4caeca55648a6e6eb0bc3507d0851778022e09ee36d7688da60'),
}
DOCS = 'https://learn.microsoft.com/windows/win32/api'


def digest(data):
    """SHA-256 of DATA with LF line endings, so CRLF checkouts verify too."""
    return hashlib.sha256(data.replace(b'\r\n', b'\n')).hexdigest()


def methods(text):
    """Own methods of each C interface: (interface, method) in header order."""
    found = []
    for match in re.finditer(r'typedef struct (I\w+)Vtbl\s*\{(.*?)\}\s*\1Vtbl;', text, re.S):
        interface, body = match[1], match[2]
        marker = f'/*** {interface} methods ***/'
        # WIDL emits inherited sections even for interfaces with no own methods.
        if '/*** IUnknown methods ***/' in body:
            body = body.partition(marker)[2]
        for name in re.findall(r'STDMETHOD_?\((?:[^,()]*,\s*)?(\w+)\)|\*(\w+)\)\s*\(', body):
            name = name[0] or name[1]
            # Overloaded DirectWrite vtable fields already include the interface.
            found.append((interface, name.removeprefix(f'{interface}_')))
    return found


def inventory(include):
    features, sources = [], []
    for header, (module, license_name, expected) in HEADERS.items():
        data = (include / header).read_bytes()
        if digest(data) != expected:
            raise ValueError(f'{header} differs from MinGW-w64 {MINGW}')
        text = data.decode('latin-1')
        sources.append(dict(name=f'MinGW-w64 {header}', version=MINGW, url=f'{TREE}/{header}',
                            sha256=expected, license=license_name))
        for name in re.findall(r'WINAPI ((?:D2D1|DWrite)\w+)\s*\(', text):
            features.append(dict(id=name, category='functions', name=name,
                                 url=f'{DOCS}/{module}/nf-{module}-{name.lower()}'))
        for interface, name in methods(text):
            features.append(dict(id=f'{interface}_{name}', category=interface,
                                 name=f'{interface}::{name}',
                                 url=f'{DOCS}/{module}/nn-{module}-{interface.lower()}'))
        declarations = {}
        for interface, _ in methods(text):
            declarations[interface] = 'Interfaces'
        for match in re.finditer(r'typedef (struct|enum) ((?:DWRITE|D2D1)_\w+)\s*\{(.*?)\}\s*\2;', text, re.S):
            kind, owner, body = match.groups()
            declarations[owner] = 'Types'
            if kind == 'enum':
                for key in re.findall(r'^\s*((?:DWRITE|D2D1)_\w+)\s*[,=]', body, re.M):
                    declarations[key] = 'Constants'
            else:
                # Match the declarator before an optional bit width, never the width.
                for key in re.findall(r'\b([A-Za-z_]\w*)\s*(?:\[[^]]+\]|:\s*\d+)?\s*;', body):
                    declarations[f'{owner}.{key}'] = 'Fields'
        for key in re.findall(r'^#define ((?:DWRITE|D2D1)_\w+)\s+\S', text, re.M):
            declarations[key] = 'Constants'
        for key in re.findall(r'^typedef [\w ]+ ((?:DWRITE|D2D1)_\w+);', text, re.M):
            declarations[key] = 'Types'
        for key, category in sorted(declarations.items()):
            if not any(item['id'] == key for item in features):
                features.append(dict(id=key, name=key, category=category, url=f'{TREE}/{header}'))
    ids = [row['id'] for row in features]
    if len(set(ids)) != len(ids):
        raise ValueError('Duplicate Direct2D inventory entries')
    # A header refresh must never re-pin a modified Windows recording.
    recordings, _ = verified_reference()
    sources.extend(recordings)
    return {'$schema': '../inventory.schema.json', 'suite': 'direct2d', 'sources': sources,
            'features': features, 'excluded': []}


def verified_reference():
    # The ZX image carries the same test font used by the standalone probe.
    fixture = (HERE / 'font_fixture.h').read_text().split('{', 1)[1].split('}', 1)[0]
    if bytes(map(int, re.findall(r'\d+', fixture))) != (ROOT / 'tests/windows/fonts/regular.ttf').read_bytes():
        raise ValueError('DirectWrite font fixture differs from regular.ttf')
    pinned = json.loads(INVENTORY.read_text())
    recording = next(source for source in pinned['sources']
                     if source['name'] == 'Windows Direct2D observations')
    data = OBSERVED.read_bytes()
    if digest(data) != recording['sha256']:
        raise ValueError('reference.txt differs from its pinned SHA-256')
    recordings = [recording]
    probes = [
        ('state', 'drawing state'),
        ('bitmap', 'bitmaps'),
        ('declarations', 'declarations'),
        ('format', 'format'),
    ]
    probes = [
        ('state', 'drawing state'),
        ('bitmap', 'bitmaps'),
        ('declarations', 'declarations'),
        ('format', 'format'),
        ('fonts', 'fonts'),
    ]
    probes = [
        ('state', 'drawing state'),
        ('bitmap', 'bitmaps'),
        ('declarations', 'declarations'),
        ('format', 'format'),
        ('fonts', 'fonts'),
        ('collection', 'collection'),
    ]
    probes = [
        ('state', 'drawing state'),
        ('bitmap', 'bitmaps'),
        ('declarations', 'declarations'),
        ('format', 'format'),
        ('fonts', 'fonts'),
        ('collection', 'collection'),
        ('layout', 'layout'),
    ]
    probes = [
        ('state', 'drawing state'),
        ('bitmap', 'bitmaps'),
        ('declarations', 'declarations'),
        ('format', 'format'),
        ('fonts', 'fonts'),
        ('collection', 'collection'),
        ('layout', 'layout'),
        ('paths', 'paths'),
    ]
    probes = [
        ('state', 'drawing state'),
        ('bitmap', 'bitmaps'),
        ('declarations', 'declarations'),
        ('format', 'format'),
        ('fonts', 'fonts'),
        ('collection', 'collection'),
        ('layout', 'layout'),
        ('paths', 'paths'),
        ('strokes', 'strokes'),
    ]
    probes = [
        ('state', 'drawing state'),
        ('bitmap', 'bitmaps'),
        ('declarations', 'declarations'),
        ('format', 'format'),
        ('fonts', 'fonts'),
        ('collection', 'collection'),
        ('layout', 'layout'),
        ('paths', 'paths'),
        ('strokes', 'strokes'),
        ('renderer', 'renderer'),
    ]
    probes = [
        ('state', 'drawing state'),
        ('bitmap', 'bitmaps'),
        ('declarations', 'declarations'),
        ('format', 'format'),
        ('fonts', 'fonts'),
        ('collection', 'collection'),
        ('layout', 'layout'),
        ('paths', 'paths'),
        ('strokes', 'strokes'),
        ('renderer', 'renderer'),
        ('analysis', 'analysis'),
    ]
    probes = [
        ('state', 'drawing state'),
        ('bitmap', 'bitmaps'),
        ('declarations', 'declarations'),
        ('format', 'format'),
        ('fonts', 'fonts'),
        ('collection', 'collection'),
        ('layout', 'layout'),
        ('paths', 'paths'),
        ('strokes', 'strokes'),
        ('renderer', 'renderer'),
        ('analysis', 'analysis'),
        ('glyphs', 'glyphs'),
    ]
    probes = [
        ('state', 'drawing state'),
        ('bitmap', 'bitmaps'),
        ('declarations', 'declarations'),
        ('format', 'format'),
        ('fonts', 'fonts'),
        ('collection', 'collection'),
        ('layout', 'layout'),
        ('paths', 'paths'),
        ('strokes', 'strokes'),
        ('renderer', 'renderer'),
        ('analysis', 'analysis'),
        ('glyphs', 'glyphs'),
        ('drawtext', 'drawtext'),
    ]
    for probe, label in probes:
        source = next(item for item in pinned['sources']
                      if item['name'] == f'Direct2D {label} (Windows under Wine)')
        path = HERE / f'{probe}-wine.txt'
        extra = path.read_bytes()
        if digest(extra) != source['sha256']:
            raise ValueError(f'{path.name} differs from its pinned SHA-256')
        recordings.append(source)
        data += extra
    return recordings, data


def record(cc):
    if os.name != 'nt':
        raise SystemExit('Recording needs Windows and its system Direct2D')
    with tempfile.TemporaryDirectory() as scratch:
        program = Path(scratch) / 'cases.exe'
        subprocess.run([cc, '-DD2D_WINDOWS_RECORD', '-std=c99', '-O2', '-Wall', '-Wextra', '-Wno-missing-braces',
                        '-include', str(ROOT / 'modules/direct2d/system.h'),
                        str(HERE / 'cases.c'), '-o', str(program), '-ld2d1', '-ldwrite',
                        '-lwindowscodecs', '-lole32', '-luuid'], check=True)
        output = subprocess.run([str(program)], check=True, capture_output=True).stdout
    OBSERVED.write_bytes(output.replace(b'\r\n', b'\n'))
    # The ZX image carries the same test font used by the standalone probe.
    fixture = (HERE / 'font_fixture.h').read_text().split('{', 1)[1].split('}', 1)[0]
    if bytes(map(int, re.findall(r'\d+', fixture))) != (ROOT / 'tests/windows/fonts/regular.ttf').read_bytes():
        raise ValueError('DirectWrite font fixture differs from regular.ttf')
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
    _, data = verified_reference()
    print(data.decode().replace('\r\n', '\n'), end='')


if __name__ == '__main__':
    main()
