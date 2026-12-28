"""Check Bionic assertion diagnostics and direct child signals outside timed runs."""

import json
import os
from pathlib import Path
import signal
import subprocess
import sys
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


def diagnostics():
    for file, line, function, message in CASES:
        context = '' if function is None else f'{function}: '
        yield f'{file}:{line}: {context}assertion "{message}" failed\n'


def device_program():
    # Observe the actual wait status before ADB reduces it to a shell code.
    source = '#define main probe_main\n' + program() + '\n#undef main\n'
    source += r"""
#include <errno.h>
#include <signal.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

static int observe_case(const char *mode, const char *expected) {
    int channel[2];
    if (pipe(channel)) return 1;
    pid_t child = fork();
    if (child < 0) return 2;
    if (!child) {
        struct rlimit limit = {0, 0};
        close(channel[0]);
        if (setrlimit(RLIMIT_CORE, &limit) || setenv("NDK_ASSERTION", mode, 1) ||
            dup2(channel[1], STDERR_FILENO) < 0) _exit(93);
        close(channel[1]);
        exit(probe_main());
    }
    close(channel[1]);
    char text[1024];
    size_t used = 0;
    int valid = 1;
    while (used < sizeof text) {
        ssize_t n = read(channel[0], text + used, sizeof text - used);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) valid = 0;
        if (n <= 0) break;
        used += (size_t)n;
    }
    close(channel[0]);
    int status;
    pid_t reaped;
    do {
        reaped = waitpid(child, &status, 0);
    } while (reaped < 0 && errno == EINTR);
    if (reaped != child || !valid || used == sizeof text) return 3;
    if (mode[0] == 'N') {
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 134) return 4;
    } else if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGABRT) {
        return 5;
    }
    if (used != strlen(expected) || memcmp(text, expected, used)) return 6;
    return 0;
}

int main(void) {
"""
    for mode, text in [('N', 'normal exit'), ('A', ''), *enumerate(diagnostics())]:
        literal = json.dumps(text, ensure_ascii=False)
        source += f'    printf("{mode} %d\\n", observe_case("{mode}", {literal}));\n'
        # A child that exits normally must not flush a preceding result again.
        source += '    if (fflush(stdout)) return 94;\n'
    return source + '    return 0;\n}\n'


def check(label, command, root):
    def run(mode, status, diagnostic):
        result = subprocess.run(command, cwd=root, capture_output=True, timeout=10,
                                env=dict(os.environ, NDK_ASSERTION=mode))
        actual = result.returncode, result.stdout, result.stderr
        if actual != (status, b'', diagnostic):
            raise ValueError(f'{label} assertion {mode}: {actual!r}, expected {status}, {diagnostic!r}')

    run('N', 134, b'normal exit')
    run('A', -signal.SIGABRT, b'')
    for index, diagnostic in enumerate(diagnostics()):
        text = diagnostic.encode()
        # Static Bionic on Linux also sends a tagged copy to stderr in the
        # absence of logd. The image writes the application diagnostic only.
        expected = text + b'libc: ' + text if label in targets.HOST else text
        run(str(index), -signal.SIGABRT, expected)
    print(label, len(CASES), 'assertions and two termination controls passed', flush=True)


def main(moto=False):
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    names = {'__assert', '__assert2', 'abort'}
    entries = {entry.split('@@')[0] for entry in pin['symbols']}
    with tempfile.TemporaryDirectory(prefix='ndk-assertions-') as directory:
        root = Path(directory)
        source = root / 'calls.c'
        source.write_text(device_program() if moto else program())
        for abi in ((targets.ARM,) if moto else (*targets.HOST, targets.ARM)):
            behavior.reference_inputs(tools, None, abi)
            if not {f'{abi}/libc.so:{name}' for name in names} <= entries:
                raise ValueError(f'{abi} missing assertion exports')
            exe = targets.build(tools, abi, source, names)
            if moto:
                raw, _, device = targets.moto_runs(exe, 0)
                expected = ['N 0', 'A 0', *(f'{index} 0' for index in range(len(CASES)))]
                if raw[abi].splitlines() != expected:
                    raise ValueError(f'Unexpected device assertion results: {raw[abi]!r}')
                print(device['model'], len(CASES), 'assertions and two termination controls passed')
                return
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
    if sys.argv[1:] == ['--moto']:
        main(moto=True)
    else:
        observe(main)
