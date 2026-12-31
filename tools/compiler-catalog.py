"""Write a trusted SDK catalog from locally built language compiler images."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src/compiler/tools'))
import bootstrap


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def catalog(base, images):
    url = urlsplit(base)
    if not ((url.scheme == 'https' and url.hostname and not url.username and not url.password)
            or (base.startswith('file:///') and not url.netloc)) or url.query or url.fragment or any(
                c.isspace() for c in base):
        raise ValueError('expected an HTTPS directory or an absolute file URI')
    version = (ROOT / 'VERSION').read_text().strip()
    seen = set()
    records = set()
    needs_jvm = False
    for image in images:
        name = image.stem
        if image.suffix != '.zx' or name in seen or name not in [*bootstrap.LANGUAGES, 'all']:
            raise ValueError(f'invalid or duplicate compiler image {image}')
        seen.add(name)
        selected = bootstrap.select(bootstrap.LANGUAGES if name == 'all' else [name])
        needs_jvm |= bootstrap.uses(selected, 'USES_JVM')
        if 'c99' not in selected:
            records.update(selected)
        expected = f'Ziran {version} {",".join(sorted(selected))}\n'
        before = digest(image)
        identity = subprocess.check_output([bootstrap.HOST, 'run', image.resolve(), '--', '--version'],
                                           env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), text=True)
        if identity != expected or digest(image) != before:
            raise ValueError(f'compiler identity or contents changed for {image}, expected {expected.strip()}')
        yield f'{version} {name} {before} {base.rstrip("/")}/{image.name}\n'
    if needs_jvm:
        subprocess.run([sys.executable, '-B', bootstrap.COMPILER / 'shared/jvm/generate.py',
                        '--check-sdk'], check=True)
    # Downloaded C-free images replay the SDK records on their first build.
    if records:
        bootstrap.prepare_libraries(records)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', required=True)
    parser.add_argument('images', type=Path, nargs='+')
    parser.add_argument('-o', '--output', type=Path, default=bootstrap.HOST.parent / 'compilers/images.sha256')
    args = parser.parse_args()
    text = ''.join(catalog(args.base, args.images))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile('w', dir=args.output.parent, delete=False) as stream:
        try:
            stream.write(text)
            stream.close()
            Path(stream.name).replace(args.output)
        finally:
            Path(stream.name).unlink(missing_ok=True)
