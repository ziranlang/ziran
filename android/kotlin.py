"""Build one portable Android image from an explicit Kotlin source set."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import android_resources
import room_schema


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('entry', type=Path)
    parser.add_argument('-o', required=True, type=Path)
    args = parser.parse_args()
    entry = args.entry.resolve()
    if entry.suffix != '.kt' or not entry.is_file():
        parser.error(f'expected Kotlin entry file at {entry}')
    if args.o.suffix != '.zx':
        parser.error('expected a .zx output path')
    if os.getenv('ZIRAN_ANDROID_IMAGE_TARGET', 'zx') != 'zx':
        parser.error('Android Kotlin sources require the zx image target')
    sources = [entry]
    if 'ZIRAN_ANDROID_KOTLIN_SOURCES' in os.environ:
        root = os.environ['ZIRAN_ANDROID_KOTLIN_SOURCES']
        if not root or not Path(root).is_dir():
            parser.error(f'invalid Kotlin source directory {root!r}')
        files = {path.resolve() for path in Path(root).rglob('*.kt') if path.is_file()}
        if entry not in files:
            parser.error(f'{entry} is outside the Kotlin source set {root}')
        sources.extend(sorted(files - {entry}))
    compiler = Path(os.environ.get('BUILD_DIR') or 'build') / 'ziran-compile'
    with TemporaryDirectory(dir=args.o.parent, prefix='.kotlin-') as temp:
        if 'ZIRAN_ANDROID_ROOM_SCHEMAS' in os.environ:
            schemas = os.environ['ZIRAN_ANDROID_ROOM_SCHEMAS']
            if not schemas or not Path(schemas).is_dir():
                parser.error(f'invalid Room schema directory {schemas!r}')
            metadata = Path(temp) / 'RoomSchema.kt'
            metadata.write_text(room_schema.generate(Path(schemas)), encoding='utf-8')
            sources.append(metadata)
        resources = os.getenv('ZIRAN_ANDROID_RES')
        namespace = os.getenv('ZIRAN_ANDROID_NAMESPACE')
        if resources and namespace:
            # The image holds resource numbers. Packaging keeps them with this list.
            api = os.getenv('ZIRAN_ANDROID_TARGET_SDK') or '35'
            bindings, _ = android_resources.link(Path(resources), namespace, api, Path(temp))
            sources.append(bindings)
            rows = [row.split() for row in bindings.with_suffix('.txt').read_text().splitlines()]
            (args.o.parent / 'resources.ids').write_text(''.join(
                f'{namespace}:{kind}/{name} = {number}\n' for _, kind, name, number in rows))
        image = Path(temp) / 'app.zx'
        result = subprocess.run([compiler, 'source', *sources, '-o', image])
        if result.returncode:
            raise SystemExit(result.returncode)
        image.replace(args.o)


if __name__ == '__main__':
    main()
