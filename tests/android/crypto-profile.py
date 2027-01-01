#!/usr/bin/env python3
"""Android's reduced OpenSSL has every algorithm Ziran's modules use.

Builds the profile the module sources select, compiles those sources against it,
checks that it has each function they call, and runs known answers on both phone ABIs."""
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MODULES = [ROOT / 'modules' / name for name in (
    'x25519/openssl.c', 'ed25519/openssl.c', 'mldsa44/openssl.c', 'argon2id/openssl.c',
    'device-secret/secret.c', 'graphics/sealed.c', 'storage/posix.c')]
ABIS = {'arm64-v8a': ('aarch64-linux-android21', 'qemu-aarch64'),
        'armeabi-v7a': ('armv7a-linux-androideabi21', 'qemu-arm')}


def run(*command, **options):
    return subprocess.run([str(part) for part in command], check=True, text=True, **options)


def main():
    sdk = Path(os.environ.get('ANDROID_SDK_ROOT') or Path.home() / 'Android/Sdk')
    ndk = Path(os.environ.get('ANDROID_NDK_HOME') or sorted((sdk / 'ndk').iterdir())[-1])
    tools = ndk / 'toolchains/llvm/prebuilt/linux-x86_64/bin'
    sqlite = Path(os.environ.get("SQLITE_HOME", Path.home() / ".local/sqlite3"))
    with tempfile.TemporaryDirectory(prefix='ziran-crypto-') as directory:
        work = Path(directory)
        builder = work / 'android-crypto'
        (work / 'openssl').mkdir()
        run(ROOT / 'tests/standalone-cc', '-O1', '-o', builder, *sorted((ROOT / 'src/compiler/tools/android_crypto').glob('*.c')))
        (work / 'sources').write_text(''.join(f'{path}\n' for path in MODULES))
        (work / 'packages').write_text('libcrypto >= 3.5.0\n')
        for abi, (target, emulator) in ABIS.items():
            prefix = Path(run(builder, abi, ndk, work / 'sources', work / 'packages', work / 'openssl',
                              stdout=subprocess.PIPE).stdout.strip())
            assert (prefix / 'complete').is_file(), f'{abi}: the modules must select a reduced profile'
            cc = [tools / 'clang', f'--target={target}', '-Os', f'-I{prefix}/include']
            library = prefix / 'lib/libcrypto.a'
            defined = set(re.findall(r' [A-Z] (\w+)$', run(
                tools / 'llvm-nm', '--defined-only', '--extern-only', library,
                stdout=subprocess.PIPE).stdout, re.M))
            for source in MODULES:
                target_object = work / 'module.o'
                run(*cc, '-std=gnu11', f'-I{ROOT}/src', f'-I{ROOT}/src/zx', f'-I{source.parent}',
                    f'-I{ROOT}/modules/crypto', f'-I{ROOT}/modules/host',
                    f'-I{sqlite}/include',
                    '-c', source, '-o', target_object)
                needed = re.findall(r'U ((?:EVP|OSSL|RAND|OPENSSL|CRYPTO|ERR)_\w+)', run(
                    tools / 'llvm-nm', target_object, stdout=subprocess.PIPE).stdout)
                missing = sorted(set(needed) - defined)
                assert not missing, f'{abi}: {source}: {missing}'
            program = work / abi
            run(*cc, '-static', ROOT / 'tests/android/crypto-profile.c', library, '-o', program)
            assert shutil.which(emulator), f'{emulator} is required'
            # 32-bit Android refuses process ids above 65535, so start in a new id range.
            run('unshare', '-rpf', emulator, program)
            print(f'crypto profile {abi}: {len(MODULES)} module sources and all known answers pass')


if __name__ == '__main__':
    main()
