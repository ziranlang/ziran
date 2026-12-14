"""Fetch the pinned Windows-native GCC used by the Wine CI job."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import urllib.request

VERSION = '2.12.1'
SHA256 = '4b83a2d99084cd47a63d7845cfcf6cb21423a2b941ef59f7b17d152d82e3333a'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    args.destination.mkdir(parents=True, exist_ok=True)
    name = f'w64devkit-x64-{VERSION}.7z.exe'
    archive = args.destination / name
    if not archive.exists():
        temporary = archive.with_suffix('.download')
        try:
            url = f'https://github.com/skeeto/w64devkit/releases/download/v{VERSION}/{name}'
            with urllib.request.urlopen(url, timeout=60) as source, temporary.open('wb') as target:
                while block := source.read(1024 * 1024):
                    target.write(block)
            temporary.replace(archive)
        finally:
            temporary.unlink(missing_ok=True)
    with archive.open('rb') as stream:
        if hashlib.file_digest(stream, 'sha256').hexdigest() != SHA256:
            raise ValueError('Windows GCC archive checksum mismatch')
    subprocess.run(['7z', 'x', '-y', '-bso0', f'-o{args.destination}', str(archive)], check=True)
    compiler = args.destination / 'w64devkit/bin/gcc.exe'
    if not compiler.is_file():
        raise ValueError('Windows GCC archive did not contain gcc.exe')
    print(compiler.resolve())


if __name__ == '__main__':
    main()
