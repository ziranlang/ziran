"""Check System V queue semantics against static Bionic in a private IPC namespace."""

import ndk_io
import ndk_msg_cases

SUITES = (ndk_msg_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/host/clib.c', 'modules/host/native.json', 'modules/host/native.c',
                 'tools/runner/register.c', 'build/zx-modules.so')
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    # ZX queues belong to one image. Give each static Bionic process the
    # same isolation, including failures, before it can create any queue.
    start = 'int main(void) {'
    source = ndk_io.program(SUITES)
    if source.count(start) != 1:
        raise ValueError('Missing message probe entry point')
    return source.replace(start, start + '''
#ifdef __BIONIC__
    if(unshare(CLONE_NEWUSER|CLONE_NEWIPC))return 80;
#endif''')


def parse(text):
    return ndk_io.parse(text, SUITES)
