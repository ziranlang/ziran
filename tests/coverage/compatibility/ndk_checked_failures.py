"""Run each failed bounds check in its own process, outside benchmark timings."""

import json
import os
from pathlib import Path
import resource
import subprocess
import tempfile

import ndk_behavior as behavior
import ndk_checked
import ndk_local
import ndk_settings
import ndk_targets as targets


def invalid_calls():
    # The actual storage is large enough even if a guard is missing. Each
    # call reports a smaller object size and must terminate before returning.
    for op in ('memcpy', 'memmove', 'mempcpy'):
        yield f'__{op}_chk(dst, src, 4, 3)'
    for op in ('SET', 'CLR', 'ISSET'):
        yield f'__FD_{op}_chk(0, &fds, sizeof(fds)-1)'
        yield f'__FD_{op}_chk(-1, &fds, sizeof(fds))'
        yield f'__FD_{op}_chk(FD_SETSIZE, &fds, sizeof(fds))'
    yield '__memset_chk(dst, 0, 4, 3)'
    for op in ('memchr', 'memrchr'):
        yield f'__{op}_chk(src, 0, 4, 3)'
    for op in ('strchr', 'strrchr'):
        yield f'__{op}_chk(src, 90, 3)'
    yield '__strlen_chk(src, 3)'
    for op in ('strcpy', 'stpcpy', 'strcat'):
        yield f'__{op}_chk(dst, src, 3)'
    for op in ('strncpy', 'stpncpy', 'strlcpy', 'strlcat', 'strncat'):
        yield f'__{op}_chk(dst, src, 4, 3)'
    for op in ('strncpy', 'stpncpy'):
        yield f'__{op}_chk2(dst, src, 4, 4, 3)'
        yield f'__{op}_chk2(dst, src, 4, 3, 5)'
    yield '__fgets_chk(dst, 4, stdin, 3)'
    yield '__fread_chk(dst, 2, 2, stdin, 3)'
    yield '__fwrite_chk(src, 2, 2, stdout, 3)'
    yield '__sprintf_chk(dst, 0, 3, "%s", src)'
    yield '__snprintf_chk(dst, 4, 0, 3, "%s", src)'
    yield 'test_vsprintf(dst, "%s%s", src, src)'
    yield 'test_vsnprintf(dst, "%s", src)'


def program(calls, *, declarations=()):
    lines = ['#define _GNU_SOURCE 1', '#include <stdio.h>', '#include <stdlib.h>', '#include <string.h>',
             *ndk_checked.declarations(), *ndk_local.declarations(capacity=3), *ndk_settings.declarations(),
             *(line for suite in declarations for line in suite.declarations()),
             'int main(void) {', '  fd_set fds; FD_ZERO(&fds);', '  char src[16] = "abcd", dst[16] = "x";',
             '  int which = atoi(getenv("NDK_CHECK"));', '  if (which == 0) return 0;',
             '  if (which == 1) abort();']
    for i, call in enumerate(calls, 2):
        lines.append(f'  if (which == {i}) {{ {call}; return 91; }}')
    return '\n'.join([*lines, '  return 92;', '}', ''])


def verify(label, command, work, calls):
    def run(index):
        return subprocess.run(command, cwd=work, env=dict(os.environ, NDK_CHECK=str(index)),
                              stdin=subprocess.DEVNULL, capture_output=True, timeout=10)

    if run(0).returncode:
        raise ValueError(f'{label} failed the normal return control')
    status = run(1).returncode
    if not status or status in (91, 92):
        raise ValueError(f'{label} failed the abort control')
    for index, call in enumerate(calls, 2):
        result = run(index)
        if result.returncode != status:
            raise ValueError(f'{label}: {call} returned {result.returncode}, expected {status}')
    print(f'{label}: {len(calls)} rejected, abort status {status}', flush=True)


def main():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    pin = json.loads((behavior.HERE / 'android-ndk.json').read_text())
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    calls = list(invalid_calls())
    names = {call.split('(')[0].replace('test_v', '__v') + ('_chk' if call.startswith('test_v') else '')
             for call in calls}
    with tempfile.TemporaryDirectory(prefix='ndk-checked-') as scratch:
        work = Path(scratch)
        src, image, native = [work / ('calls' + suffix) for suffix in ('.c', '.zx', '')]
        src.write_text(program(calls))
        for abi in targets.HOST:
            if {p.name: behavior.digest(p) for p in targets.archives(tools, abi)} != targets.ARCHIVES[abi]:
                raise ValueError('Unexpected NDK libraries')
            binary = targets.build(tools, abi, src, names)
            verify(abi, ['unshare', '--user', '--map-current-user', '--pid', '--fork', binary], work, calls)
        behavior.command(behavior.COMPILER, 'source', src, '-o', image)
        verify('zx', [behavior.RUNNER, image], work, calls)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', native)
        verify('native', [native], work, calls)


if __name__ == '__main__':
    main()
