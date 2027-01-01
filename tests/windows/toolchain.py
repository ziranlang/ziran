"""Fetch the pinned Windows-native GCC and Clang that the Wine tests compile
with. The SDK's own Windows libraries come from tools/windows/libraries.sh.
Without a destination they go into build/tools/windows of the SDK, where the
compiler on Windows finds them. On Windows, the tar.exe that Windows ships
unpacks GCC when 7-Zip is not installed."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import urllib.request
import zipfile
import zlib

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


def default_destination():
    """The Makefile's WINDOWS_TOOLCHAIN."""
    return Path(__file__).resolve().parents[2] / os.environ.get('BUILD_DIR', 'build') / 'tools/windows'


def unpack_gcc(archive, destination):
    """w64devkit is a 7-Zip self-extractor. Without 7-Zip, Windows' own tar.exe
    reads the 7z archive inside it, cut out into a file of its own first. The
    downloaded program itself never runs."""
    if os.name != 'nt' or shutil.which('7z'):
        subprocess.run(['7z', 'x', '-y', '-bso0', f'-o{destination}', str(archive)], check=True)
        return
    data = archive.read_bytes()
    # The first signature whose start header has a valid checksum: the stub
    # before the archive may contain the signature bytes too.
    start = data.find(b"7z\xbc\xaf'\x1c")
    while start >= 0 and zlib.crc32(data[start + 12:start + 32]) != int.from_bytes(
            data[start + 8:start + 12], 'little'):
        start = data.find(b"7z\xbc\xaf'\x1c", start + 1)
    if start < 0:
        raise ValueError(f'{archive.name} contains no 7z archive')
    payload = destination / f'{archive.name}.7z'
    payload.write_bytes(memoryview(data)[start:])
    del data
    tar = Path(os.environ.get('SystemRoot', r'C:\Windows')) / 'System32/tar.exe'
    try:
        subprocess.run([str(tar), '-x', '-f', str(payload), '-C', str(destination)], check=True)
    except (OSError, subprocess.CalledProcessError) as error:
        raise ValueError(f'{tar} cannot unpack {archive.name}; install 7-Zip and put 7z '
                         'on PATH') from error
    finally:
        payload.unlink(missing_ok=True)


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
    parser.add_argument('destination', type=Path, nargs='?', default=default_destination(),
                        help='default: %(default)s')
    args = parser.parse_args()
    gcc, clang = args.destination / 'w64devkit/bin/gcc.exe', args.destination / 'llvm/bin/clang.exe'
    note, versions = args.destination / 'from', f'{VERSION} {LLVM_VERSION}\n'
    if not (note.is_file() and note.read_text() == versions and gcc.is_file() and clang.is_file()):
        note.unlink(missing_ok=True)
        for old in ('w64devkit', 'llvm'):
            shutil.rmtree(args.destination / old, ignore_errors=True)
        args.destination.mkdir(parents=True, exist_ok=True)
        name = f'w64devkit-x64-{VERSION}.7z.exe'
        archive = fetch(args.destination / name,
                        f'https://github.com/skeeto/w64devkit/releases/download/v{VERSION}/{name}', SHA256)
        unpack_gcc(archive, args.destination)
        archive.unlink()
        if not gcc.is_file():
            raise ValueError('Windows GCC archive did not contain gcc.exe')
        name = f'llvm-mingw-{LLVM_VERSION}-ucrt-x86_64.zip'
        archive = fetch(args.destination / name,
                        f'https://github.com/mstorsjo/llvm-mingw/releases/download/{LLVM_VERSION}/{name}',
                        LLVM_SHA256)
        extract_clang(archive, args.destination)
        archive.unlink()
        note.write_text(versions)
    print(gcc.resolve())
    print(clang.resolve())


if __name__ == '__main__':
    main()
