"""Reuse compiled web previews between pinned site builds on the native runner."""

from functools import cache
from hashlib import sha256
import os
from pathlib import Path
import subprocess
from tempfile import NamedTemporaryFile
from zipfile import BadZipFile, ZipFile

ROOT = Path(__file__).resolve().parent.parent
# Include complete SDK trees (including gitlinks), the generator of temporary
# entries, and every external source imported by those entries. Never key on
# checkout paths, timestamps, generated HTML or coverage results.
INPUTS = (
    'src', 'modules', 'spec', 'zx-runtime', 'zx-runner', 'tools', 'types',
    'Makefile', 'VERSION', 'ziran', 'package.json', 'package-lock.json', 'tsconfig.json',
    'examples', 'site/assets/mui-preview.css', '.clang-format', '.gitmodules',
    'scripts/gallery-examples.js', 'scripts/site_mui.py', 'scripts/site_cui.py',
    'scripts/site_frameworks.py', 'scripts/site_gallery.py', 'scripts/site_preview_cache.py',
    'scripts/site_ccache.sh', '.gitea/workflows/site.yml',
)
SUFFIXES = ('.js', '-web.zx', '-native-module.mjs', '.wasm',
            '-native-derive-worker.js', '-native-theora-licenses.txt')


@cache
def runner_cache():
    # Local builds may use arbitrary untracked sources and SDK overrides.
    # Only the publishing job sets up a fresh pinned checkout and gallery ccache.
    revision = os.environ.get('GITHUB_SHA')
    directory = os.environ.get('CCACHE_DIR')
    if not revision or not directory or not directory.endswith('-gallery'):
        return None

    def read(*args):
        return subprocess.check_output(args, cwd=ROOT)

    if read('git', 'rev-parse', 'HEAD').decode().strip() != revision:
        return None
    if read('git', 'status', '--porcelain', '--ignore-submodules=none', '--', *INPUTS):
        return None
    tree = read('git', 'ls-tree', '-z', 'HEAD', '--', *INPUTS)
    versions = [read(tool, '--version') for tool in (os.environ['EMCC'], 'node', os.environ['CLANG_FORMAT'])]
    key = sha256(b'\0'.join([tree, *versions])).hexdigest()
    return PreviewCache(Path(directory + '-previews'), key)


class PreviewCache:
    """One atomic, bounded entry per preview. Never unpack arbitrary paths."""

    def __init__(self, directory, key):
        self.directory = directory
        self.key = key

    def signature(self, stem, files):
        digest = sha256(f'{self.key}/{stem}'.encode())
        for suffix, data in sorted(files.items()):
            digest.update(suffix.encode() + sha256(data).digest())
        return digest.hexdigest().encode()

    def load(self, stem):
        try:
            with ZipFile(self.directory / f'{stem}.zip') as archive:
                if archive.comment[:64] != self.key.encode():
                    return None
                files = {s: archive.read(s) for s in SUFFIXES if s in archive.namelist()}
                if archive.comment == self.key.encode() + self.signature(stem, files):
                    return files
        except (FileNotFoundError, BadZipFile, EOFError):
            pass
        return None

    def save(self, stem, files):
        self.directory.mkdir(parents=True, exist_ok=True)
        with NamedTemporaryFile(dir=self.directory, delete=False) as temporary:
            path = Path(temporary.name)
        try:
            with ZipFile(path, 'w') as archive:
                for suffix, data in files.items():
                    archive.writestr(suffix, data)
                archive.comment = self.key.encode() + self.signature(stem, files)
            path.replace(self.directory / f'{stem}.zip')
        finally:
            path.unlink(missing_ok=True)
