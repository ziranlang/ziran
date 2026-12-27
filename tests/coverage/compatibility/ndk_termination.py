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
#include <unistd.h>
static void first(void) {
  if (write(STDERR_FILENO, "A", 1) != 1) _Exit(97);
}
static void second(void) {
  if (write(STDERR_FILENO, "B", 1) != 1) _Exit(98);
}
static char buffer[128];
static int registrations;
static void bump(void) { registrations++; }
static void count(void) { if (registrations!=96) _Exit(77); }
static void handler(void) {
  fputs("handler", stdout);
  fflush(stdout);
}
int main(void) {
  const char *mode = getenv("NDK_TERMINATION");
  if (!mode || setvbuf(stdout, buffer, _IOFBF, sizeof buffer)) return 90;
  if (*mode == 'V') return write(STDOUT_FILENO, "bad", 3) == -1 ? 0 : 89;
  if (*mode == 'D') {
    if (fputs("pending", stdout) < 0 || fflush(stdout) != EOF || !ferror(stdout)) return 94;
    clearerr(stdout);
    return ferror(stdout) ? 95 : 0;
  }
  if (atexit(handler) || atexit(count)) return 96;
  for (int i=0;i<96;i++) if (atexit(bump)) return 87;
  if (*mode != 'N' && (at_quick_exit(first) || at_quick_exit(second) || at_quick_exit(second))) return 99;
  if (fputs("saved:", stdout) < 0 || fflush(*mode == 'F' ? NULL : stdout)) return 91;
  if (fputs("pending:", stdout) < 0) return 92;
  switch (*mode) {
    case 'R': return 37;
    case 'E': exit(37);
    case 'I': _Exit(37);
    case 'Z': _Exit(0);
    case 'F': _Exit(11);
    case 'A': abort();
    case 'L': _exit(29);
    case 'N': quick_exit(30);
    case 'Q': quick_exit(31);
    case 'W': quick_exit(256);
  }
  return 93;
}
'''


def check(label, command):
    for mode, status in [('R', 37), ('E', 37), ('I', 37), ('Z', 0), ('F', 11), ('A', -signal.SIGABRT),
                         ('L', 29), ('N', 30), ('Q', 31), ('W', 0)]:
        result = subprocess.run(command, capture_output=True, timeout=10,
                                env=dict(os.environ, NDK_TERMINATION=mode))
        expected = b'saved:pending:handler' if mode in ('R', 'E') else b'saved:'
        if result.stderr != (b'BBA' if mode in ('Q', 'W') else b''):
            raise ValueError(f'{label} mode {mode} quick handlers: {result.stderr!r}')
        if (result.returncode, result.stdout) != (status, expected):
            raise ValueError(f'{label} mode {mode}: {result.returncode}, {result.stdout!r}')
    with open('/dev/full', 'wb') as full:
        for mode in ('D', 'V'):
            subprocess.run(command, stdout=full, timeout=10, check=True,
                           env=dict(os.environ, NDK_TERMINATION=mode))
    print(label, 'ten exit checks and two output failure checks passed', flush=True)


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
            targets.build(tools, abi, source, {'exit', '_Exit', 'abort', '_exit', 'quick_exit', 'at_quick_exit',
                                              'fflush', 'ferror', 'clearerr'})
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        for abi in targets.HOST:
            check(abi, [work / abi])
        check('zx', [behavior.RUNNER, image])
        check('native', [native])


if __name__ == '__main__':
    observe(main)
