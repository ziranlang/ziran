"""Check Bionic assertion diagnostics and direct child signals outside timed runs."""

import json
import os
from pathlib import Path
import signal
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
from ndk_children import observe
import ndk_targets as targets


# The API takes literal text even when it includes printf directives.
CASES = (
    ('module.c', 31, None, 'count % 2 == 1'),
    ('nested/file.cc', 0, None, '"ready"'),
    ('', -1, None, ''),
    ('a%b', 2147483647, None, '%s %d %%'),
    ('module.c', 42, 'check(int)', 'x > 0'),
    ('f', -9, '', ''),
    ('a:b', 1, 'f %s', 'é != 0'),
    ('path/worker.c', 100, 'worker', 'first\nsecond'),
)


def program():
    lines = ['''#define NDEBUG 1
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static void normal_exit(void) { fputs("normal exit", stderr); fflush(stderr); }
int main(void) {
    const char *mode = getenv("NDK_ASSERTION");
    if (!mode || atexit(normal_exit)) return 90;
    int called = 0;
    assert(++called);
    if (called) return 91;
    switch (*mode) {
    case 'N': return 134;
    case 'A': abort();''']
    for index, (file, line, function, message) in enumerate(CASES):
        args = [file, line, message] if function is None else [file, line, function, message]
        call = '__assert' if function is None else '__assert2'
        values = ', '.join(json.dumps(arg, ensure_ascii=False) for arg in args)
        lines.append(f"    case '{index}': {call}({values}); break;")
    return '\n'.join([*lines, '    }', '    return 92;', '}', ''])


def check(label, command, root):
    def run(mode, status, diagnostic):
        result = subprocess.run(command, cwd=root, capture_output=True, timeout=10,
                                env=dict(os.environ, NDK_ASSERTION=mode))
        actual = result.returncode, result.stdout, result.stderr
        if actual != (status, b'', diagnostic):
            raise ValueError(f'{label} assertion {mode}: {actual!r}, expected {status}, {diagnostic!r}')

    run('N', 134, b'normal exit')
    run('A', -signal.SIGABRT, b'')
    for index, (file, line, function, message) in enumerate(CASES):
        context = '' if function is None else f'{function}: '
        text = f'{file}:{line}: {context}assertion "{message}" failed\n'.encode()
        # Static Bionic on Linux also sends a tagged copy to stderr in the
        # absence of logd. The image writes the application diagnostic only.
        expected = text + b'libc: ' + text if label in targets.HOST else text
        run(str(index), -signal.SIGABRT, expected)
    print(label, len(CASES), 'assertions and two termination controls passed', flush=True)


def main():
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    names = {'__assert', '__assert2', 'abort'}
    entries = {entry.split('@@')[0] for entry in pin['symbols']}
    with tempfile.TemporaryDirectory(prefix='ndk-assertions-') as directory:
        root = Path(directory)
        source = root / 'calls.c'
        source.write_text(program())
        for abi in (*targets.HOST, targets.ARM):
            behavior.reference_inputs(tools, None, abi)
            if not {f'{abi}/libc.so:{name}' for name in names} <= entries:
                raise ValueError(f'{abi} missing assertion exports')
            exe = targets.build(tools, abi, source, names)
            if abi in targets.HOST:
                check(abi, [exe], root)
            else:
                print(abi, 'linked only', flush=True)
        image, native = root / 'calls.zx', root / 'calls'
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        check('zx', [behavior.RUNNER, image], root)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        check('native', [native], root)


if __name__ == '__main__':
    observe(main)
