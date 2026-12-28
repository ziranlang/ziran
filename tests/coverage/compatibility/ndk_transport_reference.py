"""Verify every socket and pipe export separately from kernel-dependent neighbors."""

from ndk_children import observe
from ndk_libc_reference import verify
import ndk_filelocks
import ndk_listeners
import ndk_socketops
import ndk_splices


def main():
    for probe in (ndk_socketops, ndk_listeners, ndk_filelocks, ndk_splices):
        print(probe.__name__, flush=True)
        verify(probe)


if __name__ == '__main__':
    observe(main)
