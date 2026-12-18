"""Fetch the pinned Windows-native GCC and Clang used by the Wine CI job, plus
the pinned ANGLE build the GUI provider presents through and the pinned SQLite
release the scalar data host stores through: headers land in the GCC include
path, import libraries in the GCC library path and runtime DLLs beside the
test executables' search path."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import urllib.request
import zipfile

VERSION = '2.12.1'
SHA256 = '4b83a2d99084cd47a63d7845cfcf6cb21423a2b941ef59f7b17d152d82e3333a'


LLVM_VERSION = '20261215'
LLVM_SHA256 = '3a8a99a53ba23f48e8f9c41214e3170a97aeb1b0b7d9dd2eb4e2c514669a2797'


# ANGLE headers pinned to a single upstream commit, and the ANGLE runtime from
# one Firefox release: Firefox still ships a real libEGL/libGLESv2 pair, while
# Chrome's are loader stubs around its statically linked copy. The import
# libraries come from the committed .def files through the mingw dlltool that
# ships with the cross binutils on the build host.
ANGLE_COMMIT = 'a62df20d597ce97f6ad41fc95122daeb4d109aaf'
ANGLE_HEADERS = {
    'EGL/egl.h': 'b9669499729432653659b99ec9e92f3defed9207c480ec7926024f424e693f9a',
    'EGL/eglext.h': '92fe2e491f9374afb88e9c8d96be7288f33f27db97d06610ba5671ea732f8aae',
    'EGL/eglplatform.h': 'b748729767798d85ecf8e1923552879328a76d572327b641ce737549b391cc9c',
    'EGL/eglext_angle.h': '19067ae1c632f194859591f173cb8bc2db562489847b118fc7e61f3ef8831435',
    'GLES3/gl3.h': 'b56feb7c5a1de8ed0be161fa5205900f24d15d16fe72005ef68d236c3c39982d',
    'GLES3/gl3platform.h': 'a9e060dae5a2b11c5a889b679692b7089a10a7e03ebfbb6cf28217f6e322fb08',
    'KHR/khrplatform.h': 'e206a6931f98ffe1c5c7ece69c4f94bbe1c9279243f40cbe7782848a0d3fa2de',
}

FIREFOX_VERSION = '162.0.1'
FIREFOX_SHA256 = 'bddeb1a597f3019cb8229393c81b87e9e912f1a9b1ddd2989468ba7ed46bb4a9'
ANGLE_RUNTIME = ('libEGL.dll', 'libGLESv2.dll', 'mozglue.dll', 'msvcp140.dll',
                 'msvcp140_atomic_wait.dll', 'vcruntime140.dll', 'vcruntime140_1.dll')

# SQLite releases live under their publication year on sqlite.org. The DLL
# archive carries the runtime and its export list; the amalgamation the header.
SQLITE_VERSION = '3520000'
SQLITE_YEAR = '2026'
SQLITE_AMALGAMATION_SHA256 = '45d0fea15971dd1300e5b509f48ca134621e10d9297713b64618fbca21b325fa'
SQLITE_DLL_SHA256 = '1cde2ce20e7ef758ef1004680f1114b12c5b53fbaefcf4008f2198c32e357a55'


def fetch_file(destination, name, url, digest):
    target = destination / name
    target.parent.mkdir(parents=True, exist_ok=True)
    if not target.exists():
        temporary = target.with_suffix('.download')
        try:
            with urllib.request.urlopen(url, timeout=120) as source, temporary.open('wb') as sink:
                while block := source.read(1024 * 1024):
                    sink.write(block)
            temporary.replace(target)
        finally:
            temporary.unlink(missing_ok=True)
    with target.open('rb') as stream:
        if hashlib.file_digest(stream, 'sha256').hexdigest() != digest:
            raise ValueError(f'{target.name} checksum mismatch')
    return target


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


def install_angle(destination):
    runtime = destination / 'angle'
    runtime.mkdir(parents=True, exist_ok=True)
    for name, digest in ANGLE_HEADERS.items():
        fetch_file(destination / 'angle', name,
                   f'https://raw.githubusercontent.com/google/angle/{ANGLE_COMMIT}/include/{name}',
                   digest)
        # The provider compiles with the GCC toolchain, so its include tree
        # must sit inside the GCC installation's own search path.
        target = destination / 'w64devkit/include' / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(destination / 'angle' / name, target)
    name = f'Firefox Setup {FIREFOX_VERSION}.exe'
    archive = fetch_file(destination / 'angle', name,
                         f'https://archive.mozilla.org/pub/firefox/releases/{FIREFOX_VERSION}'
                         f'/win64/en-US/{name.replace(" ", "%20")}', FIREFOX_SHA256)
    subprocess.run(['7z', 'e', '-y', '-bso0', f'-o{runtime}', str(archive),
                    *(f'core/{dll}' for dll in ANGLE_RUNTIME)],
                   check=True, capture_output=True)
    dlltool = shutil.which('x86_64-w64-mingw32-dlltool')
    if not dlltool:
        raise ValueError('x86_64-w64-mingw32-dlltool is required to build the '
                         'ANGLE import libraries')
    for library in ('libEGL', 'libGLESv2'):
        definitions = Path(__file__).resolve().parent / 'angle' / f'{library}.def'
        target = destination / 'w64devkit/lib' / f'{library}.a'
        target.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([dlltool, '-m', 'i386:x86-64', '-d', str(definitions),
                        '-l', str(target), '-D', f'{library}.dll'], check=True)
    return runtime


def install_sqlite(include, library, cache, dlltool):
    """Provision the scalar data host's SQLite store: the pinned release's
    header into the GCC include path, an import library generated from the
    shipped export list into the GCC library path, and the runtime DLL into
    cache/sqlite for the suites to stage beside the runner."""
    header_archive = fetch(cache / f'sqlite-amalgamation-{SQLITE_VERSION}.zip',
                           f'https://www.sqlite.org/{SQLITE_YEAR}/'
                           f'sqlite-amalgamation-{SQLITE_VERSION}.zip',
                           SQLITE_AMALGAMATION_SHA256)
    dll_archive = fetch(cache / f'sqlite-dll-win-x64-{SQLITE_VERSION}.zip',
                        f'https://www.sqlite.org/{SQLITE_YEAR}/'
                        f'sqlite-dll-win-x64-{SQLITE_VERSION}.zip',
                        SQLITE_DLL_SHA256)
    runtime = cache / 'sqlite'
    runtime.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(dll_archive) as bundle:
        for name in ('sqlite3.dll', 'sqlite3.def'):
            with bundle.open(name) as source, (runtime / name).open('wb') as output:
                shutil.copyfileobj(source, output)
    include.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(header_archive) as bundle, \
            bundle.open(f'sqlite-amalgamation-{SQLITE_VERSION}/sqlite3.h') as source, \
            (include / 'sqlite3.h').open('wb') as output:
        shutil.copyfileobj(source, output)
    library.mkdir(parents=True, exist_ok=True)
    subprocess.run([dlltool, '-m', 'i386:x86-64', '-d', str(runtime / 'sqlite3.def'),
                    '-l', str(library / 'libsqlite3.a'), '-D', 'sqlite3.dll'],
                   check=True)
    return runtime


def install_angle_cross():
    """Provision the build host's MinGW-w64 cross sysroot with the same
    pinned ANGLE headers and dlltool-built import libraries the fetched
    toolchain gets, so the cross-built graphical runner links. The cache
    lives beside the fetched toolchain in CACHE_HOME."""
    gcc = shutil.which(os.environ.get('WINDOWS_CC', 'x86_64-w64-mingw32-gcc'))
    dlltool = shutil.which('x86_64-w64-mingw32-dlltool')
    if not gcc or not dlltool:
        raise ValueError('the ANGLE cross provisioning needs x86_64-w64-mingw32-gcc '
                         'and x86_64-w64-mingw32-dlltool on the build host')
    search = subprocess.run([gcc, '-print-search-dirs'], check=True,
                            capture_output=True, text=True).stdout
    library = None
    for line in search.splitlines():
        if not line.startswith('libraries: ='):
            continue
        for entry in line.removeprefix('libraries: =').split(':'):
            candidate = Path(entry)
            if (candidate.name == 'lib' and candidate.parent.name == 'x86_64-w64-mingw32'
                    and candidate.is_dir()):
                library = candidate
                break
    if not library:
        raise ValueError('could not resolve the cross sysroot library path '
                         '(gcc -print-search-dirs)')
    include = library.parent / 'include'
    if not include.is_dir():
        include = Path(subprocess.run([gcc, '-print-file-name=include'], check=True,
                                      capture_output=True, text=True).stdout.strip())
    cache = Path(os.environ.get('CACHE_HOME', Path.home() / '.cache')) / 'ziran/windows-angle'
    for name, digest in ANGLE_HEADERS.items():
        fetch_file(cache, name,
                   f'https://raw.githubusercontent.com/google/angle/{ANGLE_COMMIT}/include/{name}',
                   digest)
        target = include / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(cache / name, target)
    for lib in ('libEGL', 'libGLESv2'):
        definitions = Path(__file__).resolve().parent / 'angle' / f'{lib}.def'
        subprocess.run([dlltool, '-m', 'i386:x86-64', '-d', str(definitions),
                        '-l', str(library / f'{lib}.a'), '-D', f'{lib}.dll'], check=True)
    install_sqlite(include, library, cache, dlltool)
    return include


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cross', action='store_true',
                        help='provision the build host cross sysroot instead of '
                             'fetching the Windows-native toolchain')
    parser.add_argument('destination', type=Path, nargs='?')
    args = parser.parse_args()
    if args.cross:
        print(install_angle_cross())
        return
    if not args.destination:
        parser.error('the fetched toolchain needs a destination directory')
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
    print(install_angle(args.destination).resolve())
    dlltool = shutil.which('x86_64-w64-mingw32-dlltool')
    if not dlltool:
        raise ValueError('x86_64-w64-mingw32-dlltool is required to build '
                         'the SQLite import library')
    print(install_sqlite(args.destination / 'w64devkit/include',
                         args.destination / 'w64devkit/lib',
                         args.destination, dlltool).resolve())


if __name__ == '__main__':
    main()
