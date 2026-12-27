"""Exercise Bionic's property reader in a private, process-owned property area."""

import ndk_io
import ndk_prop_cases
import ndk_prop_setup

SUITES = (ndk_prop_cases,)
INPUTS = (*SUITES, ndk_io, ndk_prop_setup)
MODULE_INPUTS = ('modules/time/clock-host.c', 'modules/time/clock-host.h', 'modules/time/native.json',
                 'modules/host/clib.c', 'modules/host/native.json', 'modules/host/native.c',
                 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    source = ndk_io.program(SUITES)
    start, end = 'int main(void) {', '  return 0;\n}'
    if source.count(start) != 1 or not source.endswith(end + '\n'):
        raise ValueError('Missing property fixture boundary')
    body = source.removesuffix(end + '\n')
    return body.replace(start, start + '\n  if(prepare())return 87;') + '  return cleanup();\n}\n'


def parse(text):
    return ndk_io.parse(text, SUITES)
