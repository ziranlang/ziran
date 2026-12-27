"""Compare termination status, flushed bytes and exit handlers in separate processes."""

import json
import os
from pathlib import Path
import signal
import subprocess
import tempfile

import ndk_behavior as behavior
from ndk_children import observe
import ndk_targets as targets


PROGRAM = r'''#include <stdio.h>
#include <stdlib.h>
static char buffer[128];
static void handler(void) {
  fputs("handler", stdout);
  fflush(stdout);
}
int main(void) {
  const char *mode = getenv("NDK_TERMINATION");
  if (!mode || setvbuf(stdout, buffer, _IOFBF, sizeof buffer)) return 90;
  if (*mode == 'D') {
    if (fputs("pending", stdout) < 0 || fflush(stdout) != EOF || !ferror(stdout)) return 94;
    clearerr(stdout);
    return ferror(stdout) ? 95 : 0;
  }
  if (atexit(handler)) return 96;
  if (fputs("saved:", stdout) < 0 || fflush(*mode == 'F' ? NULL : stdout)) return 91;
  if (fputs("pending:", stdout) < 0) return 92;
  switch (*mode) {
    case 'R': return 37;
    case 'E': exit(37);
    case 'I': _Exit(37);
    case 'Z': _Exit(0);
    case 'F': _Exit(11);
    case 'A': abort();
  }
  return 93;
}
'''


def check(label, command):
    for mode, status in [('R', 37), ('E', 37), ('I', 37), ('Z', 0), ('F', 11), ('A', -signal.SIGABRT)]:
        result = subprocess.run(command, capture_output=True, timeout=10,
                                env=dict(os.environ, NDK_TERMINATION=mode))
        expected = b'saved:pending:handler' if mode in ('R', 'E') else b'saved:'
        if (result.returncode, result.stdout) != (status, expected):
            raise ValueError(f'{label} mode {mode}: {result.returncode}, {result.stdout!r}')
    with open('/dev/full', 'wb') as full:
        subprocess.run(command, stdout=full, timeout=10, check=True,
                       env=dict(os.environ, NDK_TERMINATION='D'))
    print(label, 'six exit checks and one failed flush passed', flush=True)


def main():
    pin = json.loads((behavior.HERE / 'android-ndk.json').read_text())
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    with tempfile.TemporaryDirectory(prefix='ndk-termination-') as scratch:
        work = Path(scratch)
        source, image, native = [work / ('calls' + suffix) for suffix in ('.c', '.zx', '')]
        source.write_text(PROGRAM)
        for abi in targets.HOST:
            behavior.reference_inputs(tools, None, abi)
            targets.build(tools, abi, source, {'exit', '_Exit', 'abort', 'fflush', 'ferror', 'clearerr'})
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        for abi in targets.HOST:
            check(abi, [work / abi])
        check('zx', [behavior.RUNNER, image])
        check('native', [native])


if __name__ == '__main__':
    observe(main)
