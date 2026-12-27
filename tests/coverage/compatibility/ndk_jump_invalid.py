"""Verify Bionic's invalid save flag handling outside the timed success path."""

import json
import os
from pathlib import Path
import signal
import subprocess
import tempfile

import ndk_behavior as behavior
from ndk_children import observe
import ndk_targets as targets


PROGRAM = '''#define _GNU_SOURCE 1
#include <stdlib.h>
#include <stdio.h>
#include <setjmp.h>
int main(void) {
  int flag = atoi(getenv("NDK_SAVE_MASK"));
  sigjmp_buf env;
  switch (sigsetjmp(env, flag)) {
    case 0:
      puts("saved");
      fflush(stdout);
      siglongjmp(env, 17);
      return 1;
    case 17:
      puts("returned");
      return 0;
    default:
      return 2;
  }
}
'''


def check(label, cmd, work):
    for flag in (0, 1, -1, 7):
        result = subprocess.run(cmd, cwd=work, env=dict(os.environ, NDK_SAVE_MASK=str(flag)),
                                text=True, capture_output=True, timeout=10)
        expected = (0, 'saved\nreturned\n') if flag in (0, 1) else (-signal.SIGABRT, '')
        if (result.returncode, result.stdout) != expected:
            raise ValueError(f'{label} mask flag {flag}: {result.returncode}, {result.stdout!r}')
    print(label, 'two returns and two rejected mask flags')


def main():
    pin = json.loads((behavior.HERE / 'android-ndk.json').read_text())
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    with tempfile.TemporaryDirectory(prefix='ndk-mask-') as scratch:
        work = Path(scratch)
        src, image, native = [work / ('calls' + suffix) for suffix in ('.c', '.zx', '')]
        src.write_text(PROGRAM)
        for abi in targets.HOST:
            if {p.name: behavior.digest(p) for p in targets.archives(tools, abi)} != targets.ARCHIVES[abi]:
                raise ValueError('Unexpected NDK libraries')
            binary = targets.build(tools, abi, src, {'sigsetjmp', 'siglongjmp'})
            check(abi, [binary], work)
        behavior.command(behavior.COMPILER, 'source', src, '-o', image)
        check('zx', [behavior.RUNNER, image], work)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        check('native', [native], work)


if __name__ == '__main__':
    observe(main)
