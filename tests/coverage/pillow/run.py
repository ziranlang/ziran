"""Compare two ZX callers with a fresh upstream Pillow run, without publishing."""

import argparse
import ast
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import PIL
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
PYTHON = HERE.parent / 'python/programs/pillow_pixels.py'
VERSION = '13.0.0'
DIGEST = '04050c2d4dd67931ce8c3cfdbc49ac4a6944d379d037c8f1d5eeeb67fba29a10'
URL = f'https://github.com/python-pillow/Pillow/blob/{VERSION}/src/PIL/Image.py'
NEW = 'PIL.Image.new'
GET = 'PIL.Image.Image.getpixel'
PUT = 'PIL.Image.Image.putpixel'
RAW = 'PIL.Image.Image.tobytes'
# One primary inventory member per observation, even for multi-operation cases.
PIXELS = [
    (NEW, 'rgb-metadata'),
    (GET, 'packed-rgb-negative-origin'),
    (PUT, 'clamped-negative-corner'),
    (RAW, 'independent-snapshot'),
    (RAW, 'rgb-row-order'),
    (NEW, 'implicit-opaque-alpha'),
    (PUT, 'transparent-rgba'),
    (GET, 'la-neighbor'),
    (RAW, 'la-channel-order'),
    (GET, 'grayscale-scalars'),
    (RAW, 'empty-width'),
    (NEW, 'negative-width'),
    (NEW, 'invalid-mode'),
    (GET, 'below-negative-bound'),
    (PUT, 'past-last-row'),
    (PUT, 'invalid-channel-count'),
    (PUT, 'failed-writes-preserve-bytes'),
    ('PIL.Image.Image.mode', 'four-modes'),
    ('PIL.Image.Image.width', 'empty-and-nonempty-widths'),
    ('PIL.Image.Image.height', 'empty-and-nonempty-heights'),
    ('PIL.Image.Image.size', 'ordered-dimensions'),
]
COLORS = [
    (PUT, 'grayscale-clipping'),
    (NEW, 'packed-la-alpha'),
    (PUT, 'singleton-negative-la'),
    (NEW, 'singleton-rgba'),
    (PUT, 'oversized-tuple-preserves-pixel'),
]
CASES = PIXELS + COLORS


def inventory():
    if sys.implementation.name != 'cpython' or sys.version_info[:3] != (3, 13, 5):
        raise SystemExit('Reference requires CPython 3.13.5')
    digest = hashlib.sha256(Path(Image.__file__).read_bytes()).hexdigest()
    if PIL.__version__ != VERSION or digest != DIGEST:
        raise SystemExit(f'Unexpected Pillow {PIL.__version__} Image.py SHA-256 {digest}')
    features = []
    for prefix, obj in [('PIL.Image', Image), ('PIL.Image.Image', Image.Image)]:
        for name in sorted(dir(obj)):
            if not name.startswith('_'):
                key = f'{prefix}.{name}'
                features.append(dict(id=key, name=key, category=prefix, url=URL))
    return {
        '$schema': '../inventory.schema.json', 'suite': 'pillow',
        'sources': [dict(name='Pillow Image.py', version=VERSION, url=URL,
                         sha256=digest, license='MIT-CMU')],
        'features': features, 'excluded': [],
    }


def observations(command, cwd, cases):
    text = subprocess.check_output(command, cwd=cwd, text=True, timeout=20)
    lines = text.splitlines()
    if len(lines) != len(cases):
        raise SystemExit(f'{command}: expected {len(cases)} observations, got {len(lines)}')
    # Normalize only Python vs JSON quoting and spacing. Preserve numeric types.
    return [json.dumps(ast.literal_eval(line), allow_nan=False) for line in lines]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inventory', action='store_true', help='print inventory only')
    args = parser.parse_args()
    data = inventory()
    names = {item['id'] for item in data['features']}
    tested = {feature for feature, case in CASES}
    if not tested <= names or len({case for feature, case in CASES}) != len(CASES):
        raise SystemExit('Unknown inventory member or duplicate case')
    if args.inventory:
        print(json.dumps(data, indent=2))
        return
    failed = set()
    with tempfile.TemporaryDirectory(prefix='pillow-zx-') as scratch:
        for stem, source, cases in [('pixels', PYTHON, PIXELS), ('colors', HERE / 'colors.py', COLORS)]:
            expected = observations([sys.executable, '-P', source], scratch, cases)
            for lang, caller in [('py', source), ('c', HERE / f'{stem}.c')]:
                image = Path(scratch) / f'{stem}-{lang}.zx'
                subprocess.run([ROOT / 'build/ziran-compile', 'source', caller, '-o', image],
                               cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                               timeout=30, check=True)
                actual = observations([ROOT / 'build/ziran-run', image], scratch, cases)
                matches = 0
                for (feature, case), want, got in zip(cases, expected, actual, strict=True):
                    if want == got:
                        matches += 1
                    else:
                        failed.add(feature)
                        print(f'{lang}-zx {feature} {case}: expected {want}, got {got}', file=sys.stderr)
                print(f'{stem} {lang}-zx {matches}/{len(cases)} matched Pillow {VERSION}')
    print(f'{len(tested - failed)} passed, {len(failed)} failing, '
          f'{len(names - tested)} untested of {len(names)} public names')
    return int(bool(failed))


if __name__ == '__main__':
    sys.exit(main())
