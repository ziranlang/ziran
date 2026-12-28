"""Run Sleep's packaged ZX image in a Linux window.

python3 -B tests/compiler/kotlin_sleep_window/run.py IMAGE STATE_DIRECTORY
runs IMAGE, the one inside the APK, on the current DISPLAY with the standard window runner.
Use a private display. Linux providers serve storage, SQLite, files and HTTP. host.c refuses
each service that exists only on Android. This shows the Compose screens on the native
renderer and says nothing about Android devices.
"""
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
PACKAGE = 'xyz.waozi.sleep.ziran'
PROVIDERS = {
    'zx_react_prepare': 'react/platform.c react/pictures.c text/html/document.c text/html/reflection.c '
                        'text/html/storage.c text/html/tokenizer.c text/html/references.c',
    'zx_scroll_prepare': 'scroll/host.c',
    'zx_websocket_prepare': 'websocket/websocket.c',
    'zx_http_prepare': 'http/protocol.c http/curl.c',
    'zx_private_storage_prepare': 'private-storage/posix.c',
    'zx_activity_lifecycle_prepare': 'host/activity-lifecycle/native.c',
    'zx_sqlite_register': 'sqlite/database.c sqlite/file.c sqlite/posix.c',
    'zx_files_register': 'files/workspace-native.c files/writer-native.c files/workspace.c files/writer.c',
    'zx_crypto_register': 'crypto/hashes.c crypto/ciphers.c crypto/native.c crypto/pbkdf2.c '
                          'crypto/openssl.c crypto/open_file.c crypto/derive_job.c',
}


def build(directory):
    refused = [path.parent.name for path in sorted((ROOT / 'modules/host').glob('*/service.json'))
               if not json.loads(path.read_text()).get('native')]
    bind = directory / 'bind.c'
    bind.write_text(
        '#include "services.h"\n'
        + ''.join(f'void {name}(ZxRuntime *, void *);\n' for name in PROVIDERS)
        + 'void sleep_refuse(ZxRuntime *, const char *);\n'
          'void sleep_services(ZxRuntime *r, void *platform) {\n'
        + ''.join(f'  {name}(r, platform);\n' for name in PROVIDERS)
        + ''.join(f'  sleep_refuse(r, "{name}");\n' for name in refused) + '}\n')
    library = directory / 'services.so'
    flags = shlex.split(subprocess.check_output(
        ['pkg-config', '--cflags', '--libs', 'gtk+-3.0', 'libcurl', 'sqlite3'], text=True))
    sources = [ROOT / 'modules' / name for names in PROVIDERS.values() for name in names.split()]
    subprocess.run(['cc', '-std=gnu11', '-O1', '-w', '-D_GNU_SOURCE', '-fPIC', '-shared', '-I', ROOT / 'src',
                    '-I', ROOT / 'modules/host', '-o', library, ROOT / 'src/zx/provider_abi.c', bind,
                    HERE / 'host.c', *sources, *flags, '-lm', '-ldl', '-lpthread'], check=True)
    return library


if __name__ == '__main__':
    image, directory = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    directory.mkdir(parents=True, exist_ok=True)
    config = directory / 'launch.json'
    config.write_text(json.dumps({'root': str(directory), 'libraries': [
        {'name': 'sleep', 'path': str(build(directory)), 'entry': 'sleep_services'}]}))
    os.environ.update(ZIRAN_ANDROID_PACKAGE=PACKAGE, XDG_DATA_HOME=str(directory / 'data'))
    (directory / 'data').mkdir(mode=0o700, exist_ok=True)
    os.execv(ROOT / 'build/ziran-ui', ['ziran-ui', '--config', str(config), str(image)])
