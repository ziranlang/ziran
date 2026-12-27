"""Compare resolver ID group changes without retaining the identifiers."""

import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
from ndk_children import observe
import ndk_targets as targets


PROGRAM = r'''#define _GNU_SOURCE 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <resolv.h>
int main(void) {
    unsigned char seen[4096];
    for (int i=0;i<=60000;i++) {
        if (!(i%30000)) memset(seen,0,sizeof seen);
        unsigned value=res_randomid();
        if ((value>>15)!=(1u^((i/30000)&1u))) return 1;
        unsigned index=(value&32767)>>3, bit=1u<<(value&7);
        if (seen[index]&bit) return 2;
        seen[index]|=bit;
    }
    return 0;
}'''


def main():
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    with tempfile.TemporaryDirectory(prefix='ndk-id-') as scratch:
        root = Path(scratch)
        source = root / 'calls.c'
        source.write_text(PROGRAM)
        for abi in targets.HOST:
            behavior.reference_inputs(tools, None, abi)
            binary = targets.build(tools, abi, source, {'__res_randomid'})
            subprocess.run([binary], cwd=root, check=True, timeout=20)
            print(abi, '60001 resolver IDs checked', flush=True)
        image, native = root / 'calls.zx', root / 'calls'
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        for label, command in [('zx', [behavior.RUNNER, image]), ('native', [native])]:
            subprocess.run(command, cwd=root, check=True, timeout=30)
            print(label, '60001 resolver IDs checked', flush=True)


if __name__ == '__main__':
    observe(main)
