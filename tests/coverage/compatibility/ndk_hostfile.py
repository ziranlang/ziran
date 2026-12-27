"""Offline Android host enumeration and reverse lookup in a private filesystem root."""

import ndk_hostfile_cases
import ndk_io
import ndk_reverse_cases

SUITES = (ndk_hostfile_cases, ndk_reverse_cases)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    # Only the static Bionic process enters the isolated fixture directory.
    # ZX already owns its image-local root. Fail before any path mutation
    # unless the namespace and root both changed successfully.
    start = 'int main(void) {'
    source = ndk_io.program(SUITES)
    if source.count(start) != 1:
        raise ValueError('Missing host enumeration entry point')
    return source.replace(start, start + '''
#ifdef __BIONIC__
    if(unshare(CLONE_NEWUSER) || chroot(".") || chdir("/"))return 80;
#endif''')


def parse(text):
    return ndk_io.parse(text, SUITES)
