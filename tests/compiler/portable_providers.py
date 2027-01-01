"""After make compiler-host, start the C image with an empty cache and no build tools."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

import languages

ROOT = languages.ROOT


def check(work):
    tools = work / 'bin'
    tools.mkdir()
    for name in ('sh', 'sha256sum', 'mktemp', 'cat', 'rm', 'grep', 'mkdir', 'ln'):
        (tools / name).symlink_to(shutil.which(name))
    cache = work / 'cache'
    env = dict(os.environ, PATH=str(tools), ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(cache),
               ZIRAN_COMPILER_IMAGES=str(ROOT / 'build/compilers'))
    source = ROOT / 'examples/hello-world/main.c'
    env['ZIRAN_APPS_ROOT'] = str(work / 'apps')
    env['ZIRAN_KEEP_CODE'] = '1'
    reference = work / 'reference.zx'
    result = languages.compile_with([languages.HOST], source, reference)
    assert not result.returncode, result.stderr
    for label in ('cold', 'warm'):
        output = work / (label + '.zx')
        start = time.monotonic()
        subprocess.run([ROOT / 'ziran', 'portable', 'build', source, '--target', 'zx', '-o', output],
                       env=env, cwd=work, check=True, timeout=90)
        elapsed = time.monotonic() - start
        assert reference.read_bytes() == output.read_bytes()
        providers = list(ROOT.glob('modules/*/build/parts/linux/*.so'))
        assert providers, 'no providers restored'
        if sys.platform.startswith('linux') and os.uname().machine == 'x86_64':
            image = ROOT / 'build/compilers/c99.zx'
            known = image.with_name('c99.zx.code').read_bytes()
            assert known[8:72].decode() == hashlib.sha256(image.read_bytes()).hexdigest()
            assert b'code'.ljust(16, b'\0') in known, 'no machine code for the compiler'
        print(label, len(providers), 'providers, identical output,', round(elapsed * 1000, 1), 'ms')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='portable-providers-') as directory:
        check(Path(directory))
