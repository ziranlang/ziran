"""Check fatal Bionic diagnostics, exit codes and normal process cleanup."""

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
#include <errno.h>
#include <err.h>
#include <error.h>
#include <stdarg.h>

static void done(void) { fputs("cleanup\n",stdout); }
static void forward(int show_errno,int status,const char *fmt,...) {
    va_list args;
    va_start(args,fmt);
    if (show_errno) verr(status,fmt,args); else verrx(status,fmt,args);
    va_end(args);
}
int main(void) {
    setprogname("/bin/fatal");
    const char *which=getenv("ZIRAN_DIAGNOSTIC");
    if (!which || atexit(done)) return 90;
    errno=EACCES;
    switch (which[0]) {
    case '1': err(31,"open %s","a"); break;
    case '2': errx(32,"offset=%04d",9); break;
    case '3': forward(1,33,"item %s %d","x",17); break;
    case '4': forward(0,34,"value=%x",31u); break;
    case '5': error(35,ENOENT,"read %s","b"); break;
    case '6': error_at_line(36,0,"a.c",53,"line %d",12); break;
    case '7': err(37,NULL); break;
    case '8': errx(38,NULL); break;
    }
    return 91;
}
'''

CASES = ('fatal: open a: Permission denied', 'fatal: offset=0009',
         'fatal: item x 17: Permission denied', 'fatal: value=1f',
         'fatal: read b: No such file or directory', 'fatal:a.c:53: line 12',
         'fatal: Permission denied', 'fatal: ')


def check(command, work):
    for index, text in enumerate(CASES, 1):
        env = dict(os.environ, ZIRAN_DIAGNOSTIC=str(index))
        result = subprocess.run(command, cwd=work, env=env, timeout=10, capture_output=True)
        actual = result.returncode, result.stdout, result.stderr
        expected = 30 + index, b'cleanup\n', (text + '\n').encode()
        if actual != expected:
            raise ValueError(f'{command[0].name} case {index}: {actual!r} != {expected!r}')
    print(command[0].name, len(CASES), 'fatal diagnostics matched', flush=True)


def main():
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    calls = {'err', 'errx', 'verr', 'verrx', 'error', 'error_at_line'}
    with tempfile.TemporaryDirectory(prefix='ndk-errors-') as scratch:
        root = Path(scratch)
        source = root / 'calls.c'
        source.write_text(PROGRAM)
        for abi in (*targets.HOST, targets.ARM):
            behavior.reference_inputs(tools, None, abi)
            exe = targets.build(tools, abi, source, calls)
            if abi == targets.ARM:
                print(abi, 'linked only', flush=True)
            else:
                check([exe], root)
        image = root / 'calls.zx'
        native = root / 'calls'
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        check([behavior.RUNNER, image], root)
        check([native], root)


if __name__ == '__main__':
    observe(main)
