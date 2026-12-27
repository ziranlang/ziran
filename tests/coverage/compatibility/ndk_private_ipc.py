"""Run static Bionic IPC probes with no host-visible keys or persistent IPC objects."""

import ndk_io


def program(suites):
    # ZX resources belong to one image. Give each static Bionic process the
    # same isolation, including failures, before it can create any resource.
    start = 'int main(void) {'
    source = ndk_io.program(suites)
    if source.count(start) != 1:
        raise ValueError('Missing IPC probe entry point')
    return source.replace(start, start + '''
#ifdef __BIONIC__
    if(unshare(CLONE_NEWUSER|CLONE_NEWIPC))return 80;
#endif''')
