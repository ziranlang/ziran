#!/usr/bin/env python3
"""OpenSSL is prepared for every ABI the Android build accepts. No compiler runs."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TARGETS = {'armeabi-v7a': 'android-arm', 'arm64-v8a': 'android-arm64',
           'x86': 'android-x86', 'x86_64': 'android-x86_64'}

accepted = re.search(r'^\s*([\w|-]*arm64-v8a[\w|-]*)\) ;;$',
                     (ROOT / 'android/build.sh').read_text(), re.M).group(1).split('|')
assert set(accepted) == set(TARGETS), accepted
with tempfile.TemporaryDirectory(prefix='openssl-abis-') as temp:
    root = Path(temp)
    module = root / 'modules/mldsa44'
    module.mkdir(parents=True)
    script = shutil.copy(ROOT / 'modules/mldsa44/prepare-android.sh', module)
    version = re.search(r'^version=(.+)$', Path(script).read_text(), re.M).group(1)
    source = root / f'build/dependencies/openssl-{version}/source'
    source.mkdir(parents=True)
    (source.parent / f'openssl-{version}.tar.gz').touch()
    tools = root / 'ndk/toolchains/llvm/prebuilt/linux-x86_64/bin'
    tools.mkdir(parents=True)
    log = root / 'log'
    for path, text in ((source / 'Configure', f'echo "$1" >>"{log}"'),
                       (tools / 'make', ':'), (tools / 'sha256sum', 'cat >/dev/null')):
        path.write_text(f'#!/bin/sh\n{text}\n')
        path.chmod(0o755)
    env = dict(os.environ, ANDROID_NDK_HOME=str(root / 'ndk'), ZIRAN_ANDROID_ABIS=' '.join(accepted),
               ZIRAN_ANDROID_DEPS=str(root / 'deps'), PATH=f"{tools}:{os.environ['PATH']}")
    subprocess.run(['sh', script], env=env, check=True)
    assert log.read_text().split() == [TARGETS[abi] for abi in accepted], log.read_text()
print('PASS OpenSSL targets for', ', '.join(accepted))
