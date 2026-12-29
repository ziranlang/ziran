"""Run with the SQLite directory populated by android/build.sh and the Android NDK.

Run the Android configuration natively and cross-link both default Android ABIs.
No APK, emulator or device is needed.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = Path(sys.argv[1]).resolve(strict=True)
NDK = (Path(os.environ['ANDROID_NDK_HOME']) if 'ANDROID_NDK_HOME' in os.environ
       else max((Path.home() / 'Android/Sdk/ndk').iterdir()))
BIN = NDK / 'toolchains/llvm/prebuilt/linux-x86_64/bin'


def symbols(path, option):
    lines = subprocess.check_output([BIN / 'llvm-nm', option, path], text=True).splitlines()
    return {line.split()[-1] for line in lines if line.split() and line.split()[-1].startswith('sqlite3_')}


def check(work, target):
    def run(*args):
        subprocess.run(args, cwd=ROOT, check=True)

    cc = [BIN / 'clang', '--target=' + target] if target else ['cc']
    cc += ['-std=gnu11', '-D_GNU_SOURCE', '-ffunction-sections', '-fdata-sections',
           '-I', SOURCE, '-I', ROOT / 'src']
    engine = work / 'sqlite.o'
    provider = work / 'provider.o'
    binary = work / 'probe'
    run(*cc, '-include', 'android/sqlite_config.h', '-c', SOURCE / 'sqlite3.c', '-o', engine)
    run(*cc, '-c', 'modules/sqlite/database.c', '-o', provider)
    required = symbols(provider, '--undefined-only')
    missing = required - symbols(engine, '--defined-only')
    if missing or 'sqlite3_set_authorizer' not in required:
        raise RuntimeError((target, 'provider symbol mismatch', sorted(missing)))
    run(*cc, 'tests/runtime/sqlite_android.c', engine, '-Wl,--gc-sections', '-lm', '-o', binary)
    if not target:
        run(binary)
    print(target or 'Host SQL and security checks', 'passed, linked probe and resolved',
          len(required), 'SQLite provider symbols', flush=True)


with tempfile.TemporaryDirectory(prefix='sqlite-android-') as tmp:
    for abi in ('', 'aarch64-linux-android24', 'armv7a-linux-androideabi24'):
        check(Path(tmp), abi)
