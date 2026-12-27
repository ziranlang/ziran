"""Generate same-package Kotlin R fields from aapt2's linked integer symbols.

Use the host and application resources together, as in android/build.sh. The
resource-only archive is for inspection and cannot run the application.
"""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'android'
IDENTIFIER = r'[a-zA-Z_][a-zA-Z_0-9]*'


def images(resources):
    """Map each drawable backed by one bitmap to its file. Compose loads these from the ZX image.

    Density variants need a choice at run time and vectors need a renderer, so both are left
    out. Referring to one from painterResource fails at compile time.
    """
    files = {}
    for path in sorted(resources.glob('drawable*/*')):
        files.setdefault(path.stem, []).append(path)
    return {name: paths[0].resolve() for name, paths in files.items()
            if len(paths) == 1 and paths[0].suffix in ('.webp', '.png', '.jpg')
            and not paths[0].name.endswith('.9.png')}


def generate(namespace, symbols, drawables=None):
    if not all(re.fullmatch(IDENTIFIER, part) for part in namespace.split('.')):
        raise ValueError(f'Invalid Android namespace {namespace!r}')
    groups = {}
    for row in symbols.splitlines():
        match = re.fullmatch(rf'int ({IDENTIFIER}) ({IDENTIFIER}) (0x7f[0-9a-fA-F]{{6}})', row)
        if not match:
            raise ValueError(f'Unsupported Android resource symbol {row!r}')
        kind, name, number = match.groups()
        fields = groups.setdefault(kind, {})
        if name in fields:
            raise ValueError(f'Duplicate Android resource {kind}/{name}')
        fields[name] = int(number, 16)
    if not groups:
        raise ValueError('Missing Android resource symbols')
    lines = [f'package {namespace}', '']
    for kind, fields in sorted(groups.items()):
        lines.append(f'internal class ZxResource_{kind} {{')
        for name, value in sorted(fields.items()):
            lines.append(f'    val {name}: Int = {value}')
        lines.extend(['}', ''])
    lines.append('internal object R {')
    for kind in sorted(groups):
        lines.append(f'    val {kind}: ZxResource_{kind} = ZxResource_{kind}()')
    lines.append('}')
    for name, path in (drawables or {}).items():
        if name not in groups.get('drawable', {}):
            raise ValueError(f'Unlinked Android drawable {name!r}')
        lines.append(f'internal val zxDrawable_{name} = zxImage({json.dumps(str(path))})')
    return '\n'.join([*lines, ''])


def link(resources, namespace, api, directory):
    sdk = Path(os.getenv('ANDROID_SDK_ROOT') or os.getenv('ANDROID_HOME') or Path.home() / 'Android/Sdk')
    tools = [path for path in (sdk / 'build-tools').glob('*/aapt2')
             if re.fullmatch(r'\d+(?:\.\d+)*', path.parent.name)]
    if not tools:
        raise FileNotFoundError(f'Missing Android build tools in {sdk}')
    aapt = max(tools, key=lambda path: tuple(map(int, path.parent.name.split('.'))))
    jar = sdk / 'platforms' / f'android-{api}' / 'android.jar'
    archives = []
    for source, name in [(HOST / 'res', 'host.zip'), (resources, 'app.zip')]:
        archive = directory / name
        subprocess.run([aapt, 'compile', '--dir', source, '-o', archive], check=True)
        archives.append(archive)
    symbols = directory / 'R.txt'
    subprocess.run([aapt, 'link', '-I', jar, '--manifest', HOST / 'ZxManifest.xml',
                    '--output-text-symbols', symbols, '-o', directory / 'resources.apk',
                    *archives], check=True)
    source = directory / 'R.kt'
    source.write_text(generate(namespace, symbols.read_text(), images(resources)))
    return source, aapt


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('resources', type=Path)
    parser.add_argument('namespace')
    parser.add_argument('api', type=int)
    parser.add_argument('directory', type=Path)
    args = parser.parse_args()
    args.directory.mkdir(parents=True, exist_ok=True)
    link(args.resources, args.namespace, args.api, args.directory)
