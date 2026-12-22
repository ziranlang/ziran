"""Fetch the pinned Windows-native GCC and Clang that the Wine tests compile
with. The SDK's own Windows libraries come from tools/windows/libraries.sh."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import urllib.request
import zipfile

VERSION = '2.12.1'
SHA256 = '4b83a2d99084cd47a63d7845cfcf6cb21423a2b941ef59f7b17d152d82e3333a'


LLVM_VERSION = '20261215'
LLVM_SHA256 = '3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797'


def fetch(archive, url, digest):
    if not archive.exists():
        temporary = archive.with_suffix('.download')
        try:
            with urllib.request.urlopen(url, timeout=60) as source, temporary.open('wb') as target:
                while block := source.read(1024 * 1024):
                    target.write(block)
            temporary.replace(archive)
        finally:
            temporary.unlink(missing_ok=True)
    with archive.open('rb') as stream:
        if hashlib.file_digest(stream, 'sha256').hexdigest() != digest:
            raise ValueError(f'{archive.name} checksum mismatch')
    return archive


def extract_clang(archive, destination):
    # Only compile LLVM IR to COFF. Headers, libraries and linking come from GCC.
    prefix = f'llvm-mingw-{LLVM_VERSION}-ucrt-x86_64/bin/'
    target = destination / 'llvm/bin'
    target.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(archive) as bundle:
        for member in bundle.namelist():
            name = member.removeprefix(prefix)
            if '/' in name or name == member or not (
                    name in ('clang.exe', 'clang-23.exe') or name.endswith('.dll')):
                continue
            with bundle.open(member) as source, (target / name).open('wb') as output:
                shutil.copyfileobj(source, output)
    if not (target / 'clang.exe').is_file():
        raise ValueError('LLVM archive did not contain clang.exe')
    return target / 'clang.exe'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    args.destination.mkdir(parents=True, exist_ok=True)
    name = f'w64devkit-x64-{VERSION}.7z.exe'
    archive = fetch(args.destination / name,
                    f'https://github.com/skeeto/w64devkit/releases/download/v{VERSION}/{name}', SHA256)
    subprocess.run(['7z', 'x', '-y', '-bso0', f'-o{args.destination}', str(archive)], check=True)
    compiler = args.destination / 'w64devkit/bin/gcc.exe'
    if not compiler.is_file():
        raise ValueError('Windows GCC archive did not contain gcc.exe')
    print(compiler.resolve())
    name = f'llvm-mingw-{LLVM_VERSION}-ucrt-x86_64.zip'
    archive = fetch(args.destination / name,
                    f'https://github.com/mstorsjo/llvm-mingw/releases/download/{LLVM_VERSION}/{name}',
                    LLVM_SHA256)
    print(extract_clang(archive, args.destination).resolve())


if __name__ == '__main__':
    main()
